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

#ifndef YOUTUBEMUSICYTDLP_H
#define YOUTUBEMUSICYTDLP_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QProcess>

#include "core/song.h"

// Helpers for running yt-dlp, which resolves the audio streams and downloads the files.
namespace YouTubeMusicYtDlp {

// Finds yt-dlp: the configured path, PATH, next to the Strawberry executable, and the usual Homebrew and pip locations.
QString FindExecutable(const QString &configured_path);
// Finds ffmpeg the same way, yt-dlp needs it to convert to Opus or MP3. Returns an empty string when it's not found.
QString FindFfmpeg();

// A JavaScript runtime for yt-dlp, which needs one to solve YouTube's challenges, without one the media URLs fail with HTTP 403.
struct JsRuntime {
  QString name;  // deno, node, quickjs or bun, as yt-dlp's --js-runtimes expects.
  QString path;
  bool isValid() const { return !path.isEmpty(); }
};
JsRuntime FindJsRuntime();

// Adds a hint to yt-dlp errors caused by a missing JavaScript runtime or an outdated yt-dlp.
QString ExplainError(const QString &error);

QString WatchUrl(const QString &video_id);
// The URL given to yt-dlp. A www.youtube.com URL: for music.youtube.com URLs yt-dlp adds the web_music client, whose streams need a PO token and fail with HTTP 403.
QString DownloadUrl(const QString &video_id);
// The yt-dlp clients tried one after the other when YouTube refuses a download (HTTP 403): yt-dlp's defaults first, then clients that don't need a PO token.
int ClientAttempts();
QStringList ClientArguments(const int attempt);
// Whether the error is YouTube refusing the stream, which another client may get past.
bool IsRefusedError(const QString &error);

// The yt-dlp format selector for the audio stream: the M4A (AAC) stream when there is one, it plays and tags everywhere.
QString AudioFormatSelector();

// Arguments used for every call, like the cookies option.
QStringList CommonArguments(const QString &cookies_from_browser);

QString CacheDirectory();
// Removes cached audio files older than the given number of days.
void PruneCache(const int days);
// Returns the cached file for a video ID, or an empty string.
QString CachedFile(const QString &video_id);

}  // namespace YouTubeMusicYtDlp

// Resolves one ytmusic: URL to a playable URL, either a direct stream URL or a cached file.
class YouTubeMusicStreamURLRequest : public QObject {
  Q_OBJECT

 public:
  explicit YouTubeMusicStreamURLRequest(const QString &ytdlp, const QStringList &common_arguments, const QUrl &media_url, const uint id, const bool cache, QObject *parent = nullptr);
  ~YouTubeMusicStreamURLRequest() override;

  void Process();
  void Cancel();

  uint id() const { return id_; }
  QUrl media_url() const { return media_url_; }

 Q_SIGNALS:
  void StreamURLFailure(const uint id, const QUrl &media_url, const QString &error);
  void StreamURLSuccess(const uint id, const QUrl &media_url, const QUrl &stream_url, const Song::FileType filetype, const int samplerate, const int bit_depth, const qint64 duration);

 private Q_SLOTS:
  void ProcessFinished(const int exit_code, const QProcess::ExitStatus exit_status);
  void ProcessError(const QProcess::ProcessError error);

 private:
  void Fail(const QString &error);

  const QString ytdlp_;
  const QStringList common_arguments_;
  const QUrl media_url_;
  const uint id_;
  const bool cache_;
  QProcess *process_;
  bool done_;
  int attempt_;
};

#endif  // YOUTUBEMUSICYTDLP_H
