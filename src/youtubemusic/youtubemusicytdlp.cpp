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

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <iterator>

#include "core/logging.h"
#include "youtubemusicytdlp.h"

using namespace Qt::Literals::StringLiterals;

namespace YouTubeMusicYtDlp {

namespace {

QStringList ExtraSearchPaths() {

  QStringList paths;
  paths << QCoreApplication::applicationDirPath();
#ifdef Q_OS_MACOS
  // GUI apps on macOS don't get the shell's PATH.
  paths << u"/opt/homebrew/bin"_s << u"/usr/local/bin"_s;
  paths << QDir::homePath() + u"/Library/Python/3.13/bin"_s << QDir::homePath() + u"/Library/Python/3.12/bin"_s << QDir::homePath() + u"/Library/Python/3.11/bin"_s;
#endif
#ifdef Q_OS_UNIX
  paths << QDir::homePath() + u"/.local/bin"_s;
#endif
#ifdef Q_OS_WIN
  paths << QDir::homePath() + u"/AppData/Local/Microsoft/WinGet/Links"_s;
  paths << QDir::homePath() + u"/scoop/shims"_s;
#endif
  // Deno's own install script puts it here on every platform.
  paths << QDir::homePath() + u"/.deno/bin"_s;
  return paths;

}

QString Find(const QString &name) {

  QString path = QStandardPaths::findExecutable(name);
  if (path.isEmpty()) path = QStandardPaths::findExecutable(name, ExtraSearchPaths());
  return path;

}

}  // namespace

QString FindExecutable(const QString &configured_path) {

  if (!configured_path.isEmpty()) {
    const QFileInfo fileinfo(configured_path);
    if (fileinfo.isFile() && fileinfo.isExecutable()) return fileinfo.absoluteFilePath();
  }
  return Find(u"yt-dlp"_s);

}

QString FindFfmpeg() {
  return Find(u"ffmpeg"_s);
}

JsRuntime FindJsRuntime() {

  // Same priority as yt-dlp: deno, node, quickjs, bun. yt-dlp only enables deno by default, so the runtime is passed explicitly.
  static const QStringList runtimes{u"deno"_s, u"node"_s, u"qjs"_s, u"bun"_s};
  for (const QString &runtime : runtimes) {
    const QString path = Find(runtime);
    if (!path.isEmpty()) {
      return JsRuntime{runtime == "qjs"_L1 ? u"quickjs"_s : runtime, path};
    }
  }
  return JsRuntime();

}

QString ExplainError(const QString &error) {

  // YouTube rejects the media URLs with 403 when yt-dlp can't solve its JavaScript challenge.
  const bool missing_runtime = error.contains("JavaScript runtime"_L1, Qt::CaseInsensitive);
  const bool forbidden = error.contains("403"_L1);
  if (!missing_runtime && !forbidden) return error;

  QString hint;
  if (!FindJsRuntime().isValid()) {
    hint = QObject::tr("YouTube needs yt-dlp to run JavaScript, and no JavaScript runtime was found. Install Deno, then restart ryTunes:");
#ifdef Q_OS_WIN
    hint += u"\n    winget install DenoLand.Deno"_s;
#elif defined(Q_OS_MACOS)
    hint += u"\n    brew install deno"_s;
#else
    hint += u"\n    curl -fsSL https://deno.land/install.sh | sh"_s;
#endif
  }
  else {
    hint = QObject::tr("YouTube refused the download. Update yt-dlp (yt-dlp -U, or winget upgrade yt-dlp), or set \"Cookies from browser\" in the YouTube Music settings.");
  }
  return error + u"\n\n"_s + hint;

}

QString WatchUrl(const QString &video_id) {
  return u"https://music.youtube.com/watch?v="_s + video_id;
}

QString DownloadUrl(const QString &video_id) {
  return u"https://www.youtube.com/watch?v="_s + video_id;
}

namespace {
// android_vr needs no PO token, web_safari has HLS streams that don't need one, tv is a last try.
const char *kFallbackClients[] = { nullptr, "android_vr", "web_safari", "tv" };
}  // namespace

int ClientAttempts() { return static_cast<int>(std::size(kFallbackClients)); }

QStringList ClientArguments(const int attempt) {
  if (attempt <= 0 || attempt >= ClientAttempts() || !kFallbackClients[attempt]) return QStringList();
  return QStringList() << u"--extractor-args"_s << u"youtube:player_client="_s + QLatin1String(kFallbackClients[attempt]);
}

bool IsRefusedError(const QString &error) {
  return error.contains("403"_L1) || error.contains("Forbidden"_L1, Qt::CaseInsensitive) || error.contains("Requested format is not available"_L1) || error.contains("Only images are available"_L1);
}

QString AudioFormatSelector() {
  return u"bestaudio[ext=m4a]/bestaudio/best"_s;
}

QStringList CommonArguments(const QString &cookies_from_browser) {

  QStringList arguments;
  arguments << u"--no-playlist"_s << u"--no-warnings"_s << u"--encoding"_s << u"utf-8"_s;
  if (!cookies_from_browser.isEmpty()) {
    arguments << u"--cookies-from-browser"_s << cookies_from_browser;
  }
  const QString ffmpeg = FindFfmpeg();
  if (!ffmpeg.isEmpty()) {
    arguments << u"--ffmpeg-location"_s << ffmpeg;
  }
  const JsRuntime js_runtime = FindJsRuntime();
  if (js_runtime.isValid()) {
    arguments << u"--js-runtimes"_s << js_runtime.name + u':' + js_runtime.path;
  }
  return arguments;

}

QString CacheDirectory() {
  return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/youtubemusic"_s;
}

void PruneCache(const int days) {

  QDir dir(CacheDirectory());
  if (!dir.exists()) return;
  const QDateTime cutoff = QDateTime::currentDateTime().addDays(-days);
  const QFileInfoList files = dir.entryInfoList(QDir::Files);
  for (const QFileInfo &fileinfo : files) {
    if (fileinfo.lastModified() < cutoff) QFile::remove(fileinfo.absoluteFilePath());
  }

}

QString CachedFile(const QString &video_id) {

  QDir dir(CacheDirectory());
  if (!dir.exists()) return QString();
  const QFileInfoList files = dir.entryInfoList(QStringList() << video_id + u".*"_s, QDir::Files);
  for (const QFileInfo &fileinfo : files) {
    // Skip partial downloads.
    if (fileinfo.suffix() == "part"_L1 || fileinfo.suffix() == "ytdl"_L1 || fileinfo.size() == 0) continue;
    return fileinfo.absoluteFilePath();
  }
  return QString();

}

}  // namespace YouTubeMusicYtDlp

YouTubeMusicStreamURLRequest::YouTubeMusicStreamURLRequest(const QString &ytdlp, const QStringList &common_arguments, const QUrl &media_url, const uint id, const bool cache, QObject *parent)
    : QObject(parent),
      ytdlp_(ytdlp),
      common_arguments_(common_arguments),
      media_url_(media_url),
      id_(id),
      cache_(cache),
      process_(nullptr),
      done_(false),
      attempt_(0) {}

YouTubeMusicStreamURLRequest::~YouTubeMusicStreamURLRequest() {
  Cancel();
}

void YouTubeMusicStreamURLRequest::Cancel() {

  if (process_) {
    QObject::disconnect(process_, nullptr, this, nullptr);
    if (process_->state() != QProcess::NotRunning) {
      process_->kill();
      process_->waitForFinished(1000);
    }
    process_->deleteLater();
    process_ = nullptr;
  }

}

void YouTubeMusicStreamURLRequest::Process() {

  const QString video_id = media_url_.path();
  if (video_id.isEmpty()) {
    Fail(tr("Invalid YouTube Music URL %1").arg(media_url_.toString()));
    return;
  }

  if (cache_) {
    const QString cached = YouTubeMusicYtDlp::CachedFile(video_id);
    if (!cached.isEmpty()) {
      done_ = true;
      Q_EMIT StreamURLSuccess(id_, media_url_, QUrl::fromLocalFile(cached), Song::FiletypeByExtension(QFileInfo(cached).suffix()), -1, -1, -1);
      return;
    }
    QDir().mkpath(YouTubeMusicYtDlp::CacheDirectory());
  }

  if (ytdlp_.isEmpty()) {
    Fail(tr("yt-dlp was not found. Install yt-dlp or set its location in the YouTube Music settings."));
    return;
  }

  QStringList arguments = common_arguments_;
  arguments << u"--no-progress"_s << u"-f"_s << YouTubeMusicYtDlp::AudioFormatSelector();
  if (cache_) {
    arguments << u"-o"_s << YouTubeMusicYtDlp::CacheDirectory() + u'/' + video_id + u".%(ext)s"_s;
    arguments << u"--print"_s << u"after_move:%(ext)s\t%(asr)s\t%(duration)s\t%(filepath)s"_s;
  }
  else {
    arguments << u"--print"_s << u"%(ext)s\t%(asr)s\t%(duration)s\t%(url)s"_s;
  }
  arguments << YouTubeMusicYtDlp::ClientArguments(attempt_);
  arguments << YouTubeMusicYtDlp::DownloadUrl(video_id);

  process_ = new QProcess(this);
  QObject::connect(process_, &QProcess::finished, this, &YouTubeMusicStreamURLRequest::ProcessFinished);
  QObject::connect(process_, &QProcess::errorOccurred, this, &YouTubeMusicStreamURLRequest::ProcessError);
  process_->start(ytdlp_, arguments);

}

void YouTubeMusicStreamURLRequest::ProcessError(const QProcess::ProcessError error) {

  if (error == QProcess::FailedToStart) {
    Fail(tr("Could not start yt-dlp (%1).").arg(ytdlp_));
  }

}

void YouTubeMusicStreamURLRequest::ProcessFinished(const int exit_code, const QProcess::ExitStatus exit_status) {

  if (!process_ || done_) return;

  const QString output = QString::fromUtf8(process_->readAllStandardOutput()).trimmed();
  const QString error_output = QString::fromUtf8(process_->readAllStandardError()).trimmed();

  if (exit_status != QProcess::NormalExit || exit_code != 0 || output.isEmpty()) {
    QString error = error_output.split(u'\n').filter(u"ERROR"_s).join(u'\n');
    if (error.isEmpty()) error = error_output;
    if (error.isEmpty()) error = tr("yt-dlp exited with code %1.").arg(exit_code);
    // YouTube refused this client's stream, the next client may work.
    if (YouTubeMusicYtDlp::IsRefusedError(error) && attempt_ + 1 < YouTubeMusicYtDlp::ClientAttempts()) {
      ++attempt_;
      qLog(Info) << "YouTubeMusic: retrying" << media_url_ << "with another yt-dlp client, attempt" << attempt_ + 1;
      process_->deleteLater();
      process_ = nullptr;
      Process();
      return;
    }
    Fail(YouTubeMusicYtDlp::ExplainError(error));
    return;
  }

  // The last line is the one printed for the selected format.
  const QStringList fields = output.split(u'\n').constLast().split(u'\t');
  if (fields.count() < 4 || fields.at(3).isEmpty() || fields.at(3) == "NA"_L1) {
    Fail(tr("Could not get the audio stream from yt-dlp."));
    return;
  }

  const QString ext = fields.at(0);
  bool ok = false;
  const int samplerate = fields.at(1).toInt(&ok);
  const double duration_sec = fields.at(2).toDouble();
  const QString location = fields.mid(3).join(u'\t');
  const QUrl stream_url = cache_ ? QUrl::fromLocalFile(location) : QUrl(location);

  done_ = true;
  Q_EMIT StreamURLSuccess(id_, media_url_, stream_url, Song::FiletypeByExtension(ext), ok ? samplerate : -1, -1, duration_sec > 0 ? static_cast<qint64>(duration_sec * 1e9) : -1);

}

void YouTubeMusicStreamURLRequest::Fail(const QString &error) {

  if (done_) return;
  done_ = true;
  qLog(Error) << "YouTubeMusic:" << error;
  Q_EMIT StreamURLFailure(id_, media_url_, error);

}
