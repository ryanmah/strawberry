/*
 * Strawberry Music Player
 * YouTube Music integration
 *
 * Strawberry is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Strawberry is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Strawberry.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef YOUTUBEMUSICSETTINGS_H
#define YOUTUBEMUSICSETTINGS_H

namespace YouTubeMusicSettings {

constexpr char kSettingsGroup[] = "YouTubeMusic";

constexpr char kEnabled[] = "enabled";
constexpr char kYtDlpPath[] = "ytdlp_path";
constexpr char kSearchDelay[] = "search_delay";
constexpr char kArtistsSearchLimit[] = "artists_search_limit";
constexpr char kAlbumsSearchLimit[] = "albums_search_limit";
constexpr char kSongsSearchLimit[] = "songs_search_limit";
constexpr char kAlbumsPerArtist[] = "albums_per_artist";
constexpr char kPlaybackMode[] = "playback_mode";
constexpr char kDownloadDirectory[] = "download_directory";
constexpr char kDownloadFormat[] = "download_format";
constexpr char kDownloadSaveCover[] = "download_save_cover";
constexpr char kDownloadEmbedCover[] = "download_embed_cover";
constexpr char kDownloadConcurrent[] = "download_concurrent";
constexpr char kCookiesFromBrowser[] = "cookies_from_browser";

enum class PlaybackMode {
  // Ask yt-dlp for a direct audio URL and let GStreamer stream it.
  Direct = 0,
  // Download the audio to a cache file first and play the file, slower to start but works when direct streams are throttled.
  Cache = 1,
};

enum class DownloadFormat {
  // The original M4A (AAC) stream, no conversion, ffmpeg not required.
  OriginalM4A = 0,
  // Opus, remuxed from the original WebM stream by ffmpeg.
  Opus = 1,
  // MP3, transcoded by ffmpeg.
  MP3 = 2,
};

constexpr bool kDefaultEnabled = false;
constexpr int kDefaultSearchDelay = 800;
constexpr int kDefaultArtistsSearchLimit = 3;
constexpr int kDefaultAlbumsSearchLimit = 8;
constexpr int kDefaultSongsSearchLimit = 20;
constexpr int kDefaultAlbumsPerArtist = 6;
// Cache is the default, it goes through yt-dlp like downloads do and is less fragile than GStreamer streaming the media URL.
constexpr PlaybackMode kDefaultPlaybackMode = PlaybackMode::Cache;
constexpr DownloadFormat kDefaultDownloadFormat = DownloadFormat::OriginalM4A;
constexpr bool kDefaultDownloadSaveCover = true;
constexpr bool kDefaultDownloadEmbedCover = true;
constexpr int kDefaultDownloadConcurrent = 2;

}  // namespace YouTubeMusicSettings

#endif  // YOUTUBEMUSICSETTINGS_H
