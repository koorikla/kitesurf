# Music licences

Every track in the game is recorded music released by its artist under CC0 1.0 Universal (public
domain dedication): free to use in a distributed game, no payment, no attribution required. The
credit below is a courtesy, not an obligation. The licence was read on each track's own Free Music
Archive page on 2026-12-06; the files were downloaded from the Internet Archive copies of the same
albums (also marked CC0).

`tracks.json` is the machine-readable copy of this table: `scripts/fetch-music.sh` downloads and
verifies the files against it, and `scripts/editor/import_music.py` applies the edits and imports
them as `/Game/Audio/<asset>`. A new track is an entry in both files.

## Stay Quiet

- Artist: Monplaisir (album: Relaxing Ukulele)
- Used as: `MU_Menu` (menu, looping)
- File: `art/music/stay-quiet.flac`, 2:13 as downloaded
- Track page (licence shown there): <https://freemusicarchive.org/music/Monplaisir/Relaxing_Ukulele/Monplaisir_-_Relaxing_Ukulele_-_05_Stay_Quiet/>
- Downloaded from: <https://archive.org/download/Monplaisir-RelaxingUkulele/Monplaisir%20-%20Relaxing%20Ukulele%20-%2005%20Stay%20Quiet.flac>
- Licence: CC0 1.0 Universal, <https://creativecommons.org/publicdomain/zero/1.0/>
- sha256: `bc9d004d28f5f9d046ca116fb6a663d302946e2523b9aab906893e199ac5fd01`
- Edits (ffmpeg, at import; the committed file is untouched): `atrim=end=132.5,volume=1.5dB,afade=t=in:d=0.5,afade=t=out:st=129.5:d=3` (trailing silence trimmed, level raised, a short fade in and a 3 s fade out so the loop turns over softly); resampled to 44.1 kHz 16-bit stereo.

## Go to the Picnic

- Artist: Loyalty Freak Music (album: POSITIVE ATTITUDE !)
- Used as: `MU_Ride1` (ride playlist)
- File: `art/music/go-to-the-picnic.mp3`, 3:07 as downloaded
- Track page (licence shown there): <https://freemusicarchive.org/music/Loyalty_Freak_Music/POSITIVE_ATTITUDE_/Loyalty_Freak_Music_-_POSITIVE_ATTITUDE__-_01_Go_to_the_Picnic/>
- Downloaded from: <https://archive.org/download/LoyaltyFreakMusicPOSITIVEATTITUDE20170920175908839/Loyalty_Freak_Music_-_01_-_Go_to_the_Picnic.mp3>
- Licence: CC0 1.0 Universal, <https://creativecommons.org/publicdomain/zero/1.0/>
- sha256: `dbeaad7bb137f39f5d3e7ee5c83b2ac53f4963cc92f3d3fe6321c490e1760cf1`
- Edits (ffmpeg, at import; the committed file is untouched): `atrim=end=186,volume=-3.1dB` (trailing silence trimmed, level lowered so the tracks sit at about the same loudness, near -16 LUFS); resampled to 44.1 kHz 16-bit stereo.

## Sweet Sun

- Artist: Loyalty Freak Music (album: POSITIVE ATTITUDE !)
- Used as: `MU_Ride2` (ride playlist)
- File: `art/music/sweet-sun.mp3`, 1:59 as downloaded
- Track page (licence shown there): <https://freemusicarchive.org/music/Loyalty_Freak_Music/POSITIVE_ATTITUDE_/Loyalty_Freak_Music_-_POSITIVE_ATTITUDE__-_04_Sweet_Sun/>
- Downloaded from: <https://archive.org/download/LoyaltyFreakMusicPOSITIVEATTITUDE20170920175908839/Loyalty_Freak_Music_-_04_-_Sweet_Sun.mp3>
- Licence: CC0 1.0 Universal, <https://creativecommons.org/publicdomain/zero/1.0/>
- sha256: `0e78c97159d005e5727fb8c406c1613047f17bfe74450d37e941dafbfe0975fa`
- Edits (ffmpeg, at import; the committed file is untouched): `atrim=end=118.7,volume=-4dB` (trailing silence trimmed, level lowered so the tracks sit at about the same loudness, near -16 LUFS); resampled to 44.1 kHz 16-bit stereo.

## Ice Cream with you

- Artist: Loyalty Freak Music (album: POSITIVE ATTITUDE !)
- Used as: `MU_Ride3` (ride playlist)
- File: `art/music/ice-cream-with-you.mp3`, 2:47 as downloaded
- Track page (licence shown there): <https://freemusicarchive.org/music/Loyalty_Freak_Music/POSITIVE_ATTITUDE_/Loyalty_Freak_Music_-_POSITIVE_ATTITUDE__-_05_Ice_Cream_with_you/>
- Downloaded from: <https://archive.org/download/LoyaltyFreakMusicPOSITIVEATTITUDE20170920175908839/Loyalty_Freak_Music_-_05_-_Ice_Cream_with_you.mp3>
- Licence: CC0 1.0 Universal, <https://creativecommons.org/publicdomain/zero/1.0/>
- sha256: `3c4f6ee9c73ce0a3d2bbb545e0f5b050f5e6c1561b6518f758388e09ffaa59d9`
- Edits (ffmpeg, at import; the committed file is untouched): `atrim=end=166.7,volume=-2.8dB` (trailing silence trimmed, level lowered so the tracks sit at about the same loudness, near -16 LUFS); resampled to 44.1 kHz 16-bit stereo.

## Yippee !

- Artist: Loyalty Freak Music (album: POSITIVE ATTITUDE !)
- Used as: `MU_Ride4` (ride playlist)
- File: `art/music/yippee.mp3`, 2:10 as downloaded
- Track page (licence shown there): <https://freemusicarchive.org/music/Loyalty_Freak_Music/POSITIVE_ATTITUDE_/Loyalty_Freak_Music_-_POSITIVE_ATTITUDE__-_08_Yippee_/>
- Downloaded from: <https://archive.org/download/LoyaltyFreakMusicPOSITIVEATTITUDE20170920175908839/Loyalty_Freak_Music_-_08_-_Yippee_.mp3>
- Licence: CC0 1.0 Universal, <https://creativecommons.org/publicdomain/zero/1.0/>
- sha256: `6e227853ce8ef7094aa3847f62e8c032794ff45a46d5e3d510d69eccc8b6d564`
- Edits (ffmpeg, at import; the committed file is untouched): `atrim=end=127.2,volume=-3.2dB` (trailing silence trimmed, level lowered so the tracks sit at about the same loudness, near -16 LUFS); resampled to 44.1 kHz 16-bit stereo.

## What was retired

The synthesised loops (`MU_RideBase`, `MU_RideAir` and the old `MU_Menu`, from
`scripts/editor/make_music_wavs.py`) are no longer used; the script is deleted.
