# YouTube Music in this Strawberry fork

This fork adds a **YouTube Music** tab to Strawberry. In it you can search YouTube Music, play results, and download songs or whole albums into your local collection.

It needs no Google account: search uses YouTube Music's public web API, the same one music.youtube.com uses when you aren't signed in. Playback and downloads go through [yt-dlp](https://github.com/yt-dlp/yt-dlp).

## Requirements

| Needed for | Linux / Steam Deck | Windows | macOS |
|---|---|---|---|
| **yt-dlp** (required for playing and downloading) | `pipx install yt-dlp` or your distro's package | `winget install yt-dlp` or put `yt-dlp.exe` next to `strawberry.exe` | `brew install yt-dlp` |
| **Deno** (JavaScript runtime yt-dlp needs for YouTube; without it you get HTTP 403) | `curl -fsSL https://deno.land/install.sh \| sh` | included in the installer, or `winget install DenoLand.Deno` | `brew install deno` |
| **ffmpeg** (only for the Opus/MP3 download formats) | distro package | `winget install ffmpeg` | `brew install ffmpeg` |

Strawberry looks for yt-dlp in this order:

1. the path set in Settings → YouTube Music
2. `PATH`
3. the folder that contains the Strawberry executable
4. `~/.local/bin`, Homebrew (`/opt/homebrew/bin`, `/usr/local/bin`), WinGet links and Scoop shims

macOS GUI apps don't inherit your shell's `PATH`, which is why step 4 exists.

Keep yt-dlp up to date (`yt-dlp -U`, `pipx upgrade yt-dlp` or `brew upgrade yt-dlp`). When YouTube changes something, a yt-dlp update usually fixes playback.

## Windows installer

`.github/workflows/windows-installer.yaml` builds `StrawberrySetup-<version>-mingw-x64.exe` on GitHub Actions. It uses upstream's MXE cross-compile image and bundles the current `yt-dlp.exe`, after checking its SHA-256 against the yt-dlp release.

* **Push to the `youtube-music` branch, or run *Windows installer* from the Actions tab:** the installer is attached to the run under *Artifacts*.
* **Push a tag like `v1.2.15-ytm1`:** the installer is also published as a GitHub Release.

Forks have Actions turned off until you enable them in the fork's *Actions* tab. A cold build takes about 30–40 minutes; ccache speeds up later runs.

The installer uses upstream's product name and install folder, so it replaces an official Strawberry install and keeps its settings and collection.

The bundled yt-dlp ages. YouTube breaks old versions every few weeks or months. Strawberry checks `PATH` before its own folder, so `winget install yt-dlp` (then `winget upgrade yt-dlp`) gives you a copy that overrides the bundled one and is easy to update. Re-running the workflow also picks up the latest release.

## Using it

1. Go to **Settings → YouTube Music**, tick **Enable**, and press OK. A *YouTube Music* tab appears in the sidebar.
2. Search for artists, albums or songs. Use the radio buttons under the search box to pick the type.
   - **Albums** search loads each album's full track list.
   - **Artists** search loads each artist's albums and singles, and their track lists.
3. Double-click a result, or drag it to a playlist, to play it.
4. Right-click a song, album or artist and choose **Download to collection**. Downloads show in the task area at the bottom of the window. When they finish, Strawberry runs an incremental collection scan, so the new files show up in your Collection tab.

### Where downloads go

Files are saved as `Album Artist/Album/NN - Title.ext`. A song with no album goes to `Artist/Singles/Title.ext`.

The download folder is the one set in settings. If none is set, it's your first collection folder. A custom folder only shows up in the Collection tab if it's inside one of your collection folders.

Each downloaded file gets these tags, taken from YouTube Music: title, artists, album artist, album, track number and year. The `comment` tag holds the original `music.youtube.com/watch?v=…` link. The album cover is saved as `cover.jpg` in the album folder and embedded in the file; both can be turned off.

A song whose file already exists is skipped, so downloading the same album twice is harmless.

### Formats

| Format | Notes |
|---|---|
| Original M4A/AAC (default) | YouTube's ~128–256 kbps AAC stream, copied without re-encoding. Needs no ffmpeg and is tagged with TagLib. |
| Opus | YouTube's Opus stream remuxed into `.opus`. Needs ffmpeg. |
| MP3 | Re-encoded with ffmpeg. Lossy-to-lossy, so use it only for players that need MP3. |

### Playback modes

* **Stream directly** (default): yt-dlp resolves a direct audio URL and GStreamer streams it. Starts in about 1–3 s.
* **Download to cache, then play**: yt-dlp downloads the track to `~/.cache/strawberry/youtubemusic` (or the platform's cache folder) and Strawberry plays the file. Use this if direct streams stall or return 403. Cached files are reused and deleted after 7 days.

### "Sign in to confirm you're not a bot"

Sometimes YouTube asks yt-dlp to sign in. If that happens, set **Cookies from browser** to a browser where you're logged in to YouTube. yt-dlp then reads that browser's cookies. Search keeps working anonymously either way.

## How it's built

| File | Role |
|---|---|
| `src/youtubemusic/youtubemusicparser.*` | Pure parsers for InnerTube search and browse JSON, ported from [ytmusicapi](https://github.com/sigma67/ytmusicapi)'s paths. Tested against real responses in `tests/data/youtubemusic_responses.json`. |
| `src/youtubemusic/youtubemusicrequest.*` | Runs a search, then the album and artist browse requests (4 at a time). Results stream into the search view as they arrive. |
| `src/youtubemusic/youtubemusicservice.*` | The `StreamingService`: search debounce, settings, stream URL requests, owns the downloader. |
| `src/youtubemusic/youtubemusicurlhandler.*` | Resolves `ytmusic:<videoId>` playlist URLs when a track starts. |
| `src/youtubemusic/youtubemusicytdlp.*` | Finds yt-dlp and ffmpeg, builds arguments, handles the stream URL / cache request. |
| `src/youtubemusic/youtubemusicdownloader.*` | yt-dlp download queue → TagLib tagging (via `TaggerClient`) → cover art → `CollectionManager::IncrementalScan()`. |
| `src/settings/youtubemusicsettingspage.*` | The settings page. |

Changes to shared code are kept small:

* `Song::Source::YouTubeMusic = 15` and the `ytmusic` URL scheme
* a `StreamingViewType::Search` tab type for services without favorites
* `StreamingService::can_download()` / `DownloadSongs()`, which add a *Download to collection* action to any streaming search view that supports it

Build switch: `-DENABLE_YOUTUBEMUSIC=ON` (the default). Turn it off to build without the feature.

Run the parser tests with `ninja youtubemusicparser_test && ./tests/youtubemusicparser_test`.

## Limits and next steps

* No account features yet: library, liked songs and playlists. The plan is to reuse the browser cookies for InnerTube requests and fill the favorites tabs like the Tidal/Qobuz services.
* No playlist or video search, and artist pages show only the albums and singles in the artist's carousels (YouTube Music's own "more" pages aren't followed).
* InnerTube is an unofficial API, and YouTube changes it now and then. When search breaks, compare `youtubemusicparser.cpp` with the current ytmusicapi parsers.
* Downloading from YouTube is against YouTube's Terms of Service. Use this for content you have the rights to.
