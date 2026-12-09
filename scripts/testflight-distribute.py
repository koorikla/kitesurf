# /// script
# requires-python = ">=3.10"
# dependencies = ["pyjwt[crypto]>=2.8", "requests>=2.31"]
# ///
"""Hands an uploaded build to TestFlight testers: waits until App Store Connect has processed it,
writes its "What to Test" notes, adds it to a beta group and submits it for Beta App Review.

    uv run scripts/testflight-distribute.py <build number> [--group Friends] [--notes "..."]

scripts/upload-testflight.sh runs this after each upload. The first build of a version gets
Apple's full review (hours to a day); later builds of the same version are usually approved
within minutes. The API key is read as upload-testflight.sh reads it, from
~/.appstoreconnect/kitesurf.env and ~/.appstoreconnect/private_keys/AuthKey_<id>.p8, or from
ASC_ISSUER_ID, ASC_KEY_ID and ASC_KEY_PATH in the environment.
"""
import argparse
import os
import sys
import time

import jwt
import requests

API = "https://api.appstoreconnect.apple.com"
BUNDLE_ID = "com.koorikla.kitesurf"


def load_key():
    env = {}
    path = os.path.expanduser("~/.appstoreconnect/kitesurf.env")
    if os.path.exists(path):
        for line in open(path):
            if "=" in line and not line.lstrip().startswith("#"):
                k, v = line.strip().split("=", 1)
                env[k] = v
    env.update({k: v for k, v in os.environ.items() if k.startswith("ASC_")})
    for k in ("ASC_ISSUER_ID", "ASC_KEY_ID"):
        if not env.get(k):
            sys.exit(f"ERROR: {k} is not set (environment or {path})")
    key_path = env.get("ASC_KEY_PATH") or os.path.expanduser(
        f"~/.appstoreconnect/private_keys/AuthKey_{env['ASC_KEY_ID']}.p8")
    return env["ASC_ISSUER_ID"], env["ASC_KEY_ID"], open(key_path).read()


class Api:
    def __init__(self):
        self.issuer, self.key_id, self.key = load_key()

    def headers(self):
        now = int(time.time())
        token = jwt.encode({"iss": self.issuer, "iat": now, "exp": now + 1200, "aud": "appstoreconnect-v1"},
                           self.key, algorithm="ES256", headers={"kid": self.key_id, "typ": "JWT"})
        return {"Authorization": f"Bearer {token}"}

    def call(self, method, path, **kwargs):
        r = requests.request(method, API + path, headers=self.headers(), timeout=60, **kwargs)
        return r.status_code, r.json() if r.text else {}

    def get(self, path, **params):
        status, body = self.call("GET", path, params=params)
        if status >= 400:
            sys.exit(f"ERROR: GET {path}: {status} {errors(body)}")
        return body["data"]


def errors(body):
    return "; ".join(f"{e.get('code')}: {e.get('detail') or e.get('title')}" for e in body.get("errors", []))


def wait_for_build(api, app_id, version, timeout_s):
    deadline = time.time() + timeout_s
    last = None
    while time.time() < deadline:
        uploads = [u for u in api.get(f"/v1/apps/{app_id}/buildUploads")
                   if u["attributes"]["cfBundleVersion"] == version]
        state = uploads[0]["attributes"]["state"] if uploads else {}
        if state.get("state") == "FAILED":
            sys.exit("ERROR: App Store Connect rejected the upload: "
                     + "; ".join(f"{e['code']}: {e['description']}" for e in state.get("errors", [])))
        builds = api.get("/v1/builds", **{"filter[app]": app_id, "filter[version]": version})
        processing = builds[0]["attributes"]["processingState"] if builds else None
        now = (state.get("state"), processing)
        if now != last:
            print(f"  upload {now[0] or 'not seen yet'}, build {now[1] or 'not listed yet'}", flush=True)
            last = now
        if processing in ("FAILED", "INVALID"):
            sys.exit(f"ERROR: build {version} is {processing}")
        if processing == "VALID":
            return builds[0]["id"]
        time.sleep(30)
    sys.exit(f"ERROR: build {version} was not processed within {timeout_s // 60} min")


def retry(what, fn, tries=10, wait_s=60):
    """App Store Connect can take a few minutes to let a just-processed build be used everywhere."""
    for attempt in range(tries):
        status, body = fn()
        if status < 400:
            return status, body
        if status not in (404, 422) or attempt == tries - 1:
            return status, body
        print(f"  {what}: {status} {errors(body)}; retrying in {wait_s} s", flush=True)
        time.sleep(wait_s)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("version", help="the build number (CFBundleVersion) that was uploaded")
    parser.add_argument("--group", default=os.environ.get("TESTFLIGHT_GROUP", "Friends"))
    parser.add_argument("--notes", default=os.environ.get("TESTFLIGHT_NOTES", ""))
    parser.add_argument("--timeout-min", type=int, default=45)
    args = parser.parse_args()

    api = Api()
    apps = api.get("/v1/apps", **{"filter[bundleId]": BUNDLE_ID, "fields[apps]": "primaryLocale"})
    if not apps:
        sys.exit(f"ERROR: no App Store Connect app with bundle id {BUNDLE_ID}")
    app_id, primary_locale = apps[0]["id"], apps[0]["attributes"]["primaryLocale"]

    groups = [g for g in api.get(f"/v1/apps/{app_id}/betaGroups") if g["attributes"]["name"] == args.group]
    if not groups:
        sys.exit(f"ERROR: no beta group named {args.group!r}")
    group = groups[0]

    print(f"=== Waiting for App Store Connect to process build {args.version} ===", flush=True)
    build_id = wait_for_build(api, app_id, args.version, args.timeout_min * 60)

    # Beta App Review reads the notes in the app's primary locale; write every locale the app's
    # beta description has, so none is left empty.
    locales = {primary_locale} | {l["attributes"]["locale"] for l in api.get(f"/v1/apps/{app_id}/betaAppLocalizations")}
    existing = {l["attributes"]["locale"]: l["id"] for l in api.get(f"/v1/builds/{build_id}/betaBuildLocalizations")}
    if args.notes:
        for locale in sorted(locales):
            if locale in existing:
                status, body = api.call("PATCH", f"/v1/betaBuildLocalizations/{existing[locale]}", json={"data": {
                    "type": "betaBuildLocalizations", "id": existing[locale], "attributes": {"whatsNew": args.notes}}})
            else:
                status, body = retry(f"notes {locale}", lambda: api.call("POST", "/v1/betaBuildLocalizations", json={"data": {
                    "type": "betaBuildLocalizations", "attributes": {"locale": locale, "whatsNew": args.notes},
                    "relationships": {"build": {"data": {"type": "builds", "id": build_id}}}}}))
            print(f"  What to Test ({locale}): {'ok' if status < 400 else errors(body)}", flush=True)

    status, body = retry("add to group", lambda: api.call(
        "POST", f"/v1/betaGroups/{group['id']}/relationships/builds",
        json={"data": [{"type": "builds", "id": build_id}]}))
    if status >= 400:
        sys.exit(f"ERROR: adding the build to {args.group}: {status} {errors(body)}")
    print(f"  added to the {args.group} group", flush=True)

    if group["attributes"].get("isInternalGroup"):
        print("Internal group: testers get the build now, without review.")
        return
    submitted = api.get("/v1/betaAppReviewSubmissions", **{"filter[build]": build_id})
    if submitted:
        print(f"Build {args.version} is already submitted for Beta App Review: "
              f"{submitted[0]['attributes']['betaReviewState']}.")
        return
    status, body = retry("submit for review", lambda: api.call("POST", "/v1/betaAppReviewSubmissions", json={"data": {
        "type": "betaAppReviewSubmissions", "relationships": {"build": {"data": {"type": "builds", "id": build_id}}}}}))
    if status >= 400:
        sys.exit(f"ERROR: submitting for Beta App Review: {status} {errors(body)}")
    state = body["data"]["attributes"]["betaReviewState"]
    print(f"Submitted build {args.version} for Beta App Review: {state}.")
    link = group["attributes"].get("publicLink")
    if link:
        print(f"Testers get it through {link} once it is approved.")


if __name__ == "__main__":
    main()
