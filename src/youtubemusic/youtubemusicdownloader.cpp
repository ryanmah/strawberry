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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QNetworkRequest>
#include <QNetworkReply>

#include "core/logging.h"
#include "core/taskmanager.h"
#include "core/networkaccessmanager.h"
#include "collection/collectionmanager.h"
#include "collection/collectionbackend.h"
#include "collection/collectiondirectory.h"
#include "tagger/taggerclient.h"
#include "tagger/taggerreply.h"
#include "tagger/savetagsoptions.h"
#include "tagger/savetagcoverdata.h"
#include "youtubemusicytdlp.h"
#include "youtubemusicdownloader.h"

using std::make_shared;
using namespace Qt::Literals::StringLiterals;
using namespace YouTubeMusicSettings;

namespace {
constexpr char kProgressPrefix[] = "SBDL ";
constexpr char kFilePrefix[] = "SBFILE ";
const QStringList kAudioExtensions = QStringList() << u"m4a"_s << u"opus"_s << u"mp3"_s << u"ogg"_s << u"webm"_s << u"flac"_s << u"aac"_s;
}  // namespace

YouTubeMusicDownloader::YouTubeMusicDownloader(const SharedPtr<TaskManager> task_manager,
                                               const SharedPtr<TaggerClient> tagger_client,
                                               const SharedPtr<CollectionManager> collection_manager,
                                               const SharedPtr<NetworkAccessManager> network,
                                               QObject *parent)
    : QObject(parent),
      task_manager_(task_manager),
      tagger_client_(tagger_client),
      collection_manager_(collection_manager),
      network_(network),
      task_id_(-1),
      total_(0),
      done_(0),
      downloaded_(0),
      skipped_(0),
      failed_(0) {}

YouTubeMusicDownloader::~YouTubeMusicDownloader() {
  CancelAll();
}

void YouTubeMusicDownloader::CancelAll() {

  // The cancelled songs are finished without success for whoever shows them.
  for (const Job *job : std::as_const(queue_)) Q_EMIT SongFinished(job->song.song_id(), false);
  for (const Job *job : std::as_const(running_)) Q_EMIT SongFinished(job->song.song_id(), false);
  failed_songs_.clear();
  qDeleteAll(queue_);
  queue_.clear();
  for (Job *job : std::as_const(running_)) {
    if (job->process) {
      QObject::disconnect(job->process, nullptr, this, nullptr);
      job->process->kill();
      job->process->waitForFinished(1000);
    }
    delete job;
  }
  running_.clear();
  queued_video_ids_.clear();
  if (task_id_ != -1 && task_manager_) task_manager_->SetTaskFinished(task_id_);
  task_id_ = -1;

}

QString YouTubeMusicDownloader::SanitizeFilename(QString name) {

  static const QRegularExpression invalid(u"[<>:\"/\\\\|?*\\x00-\\x1F]"_s);
  name.replace(invalid, u"_"_s);
  name = name.simplified();
  // Windows doesn't allow trailing dots and spaces.
  while (name.endsWith(u'.') || name.endsWith(u' ')) name.chop(1);
  if (name.isEmpty()) name = u"_"_s;
  if (name.length() > 120) name = name.left(120).trimmed();
  return name;

}

QString YouTubeMusicDownloader::RelativeBasePath(const Song &song) {

  const QString artist = SanitizeFilename(song.effective_albumartist().isEmpty() ? tr("Unknown Artist") : song.effective_albumartist());
  const QString title = SanitizeFilename(song.title().isEmpty() ? song.song_id() : song.title());

  if (song.album().isEmpty()) {
    return artist + u"/Singles/"_s + title;
  }

  const QString album = SanitizeFilename(song.album());
  if (song.track() > 0) {
    return artist + u'/' + album + u'/' + u"%1 - %2"_s.arg(song.track(), 2, 10, QLatin1Char('0')).arg(title);
  }
  return artist + u'/' + album + u'/' + title;

}

QString YouTubeMusicDownloader::ExistingFile(const QString &base_path) {

  for (const QString &ext : kAudioExtensions) {
    const QString filename = base_path + u'.' + ext;
    if (QFile::exists(filename)) return filename;
  }
  return QString();

}

QString YouTubeMusicDownloader::DownloadDirectory() const {

  if (!options_.directory.isEmpty()) return options_.directory;

  // Default to the first collection directory.
  if (collection_manager_ && collection_manager_->backend()) {
    const CollectionDirectoryList directories = collection_manager_->backend()->GetAllDirectories();
    for (const CollectionDirectory &directory : directories) {
      if (!directory.path.isEmpty() && QDir(directory.path).exists()) return directory.path;
    }
  }

  return QString();

}

void YouTubeMusicDownloader::Download(const SongList &songs) {

  if (options_.ytdlp.isEmpty()) {
    Q_EMIT Error(tr("yt-dlp was not found. Install yt-dlp or set its location in the YouTube Music settings."));
    return;
  }

  if ((options_.format == DownloadFormat::Opus || options_.format == DownloadFormat::MP3) && YouTubeMusicYtDlp::FindFfmpeg().isEmpty()) {
    Q_EMIT Error(tr("Converting to Opus or MP3 needs ffmpeg, which was not found. Install ffmpeg or choose the original M4A format in the YouTube Music settings."));
    return;
  }

  const QString directory = DownloadDirectory();
  if (directory.isEmpty()) {
    Q_EMIT Error(tr("There is no download directory. Add a directory to your collection, or set one in the YouTube Music settings."));
    return;
  }

  for (const Song &song : songs) {
    if (song.source() != Song::Source::YouTubeMusic || song.song_id().isEmpty()) continue;
    if (queued_video_ids_.contains(song.song_id())) continue;
    Job *job = new Job;
    job->song = song;
    job->base_path = QDir(directory).filePath(RelativeBasePath(song));
    queued_video_ids_.insert(song.song_id());
    queue_.enqueue(job);
    Q_EMIT SongQueued(song);
    ++total_;
  }

  if (total_ > 0 && task_id_ == -1) {
    task_id_ = task_manager_->StartTask(tr("Downloading from YouTube Music"));
  }
  UpdateTask();
  StartJobs();

}

void YouTubeMusicDownloader::StartJobs() {

  while (running_.count() < qMax(1, options_.concurrent) && !queue_.isEmpty()) {
    Job *job = queue_.dequeue();
    running_ << job;
    StartJob(job);
  }

}

void YouTubeMusicDownloader::StartJob(Job *job) {

  if (!ExistingFile(job->base_path).isEmpty()) {
    ++skipped_;
    JobDone(job, true);
    return;
  }

  if (!QDir().mkpath(QFileInfo(job->base_path).absolutePath())) {
    JobFailed(job, tr("Could not create the directory %1.").arg(QFileInfo(job->base_path).absolutePath()));
    return;
  }

  QStringList arguments = options_.common_arguments;
  switch (options_.format) {
    case DownloadFormat::OriginalM4A:
      arguments << u"-f"_s << YouTubeMusicYtDlp::AudioFormatSelector();
      // The fallback clients may only have streams with video (HLS), the audio is kept as M4A, without re-encoding when it's AAC already.
      if (job->attempt > 0 && !YouTubeMusicYtDlp::FindFfmpeg().isEmpty()) arguments << u"-x"_s << u"--audio-format"_s << u"m4a"_s;
      break;
    case DownloadFormat::Opus:
      arguments << u"-f"_s << u"bestaudio[acodec=opus]/bestaudio/best"_s << u"-x"_s << u"--audio-format"_s << u"opus"_s;
      break;
    case DownloadFormat::MP3:
      arguments << u"-f"_s << u"bestaudio/best"_s << u"-x"_s << u"--audio-format"_s << u"mp3"_s << u"--audio-quality"_s << u"0"_s;
      break;
  }
  arguments << YouTubeMusicYtDlp::ClientArguments(job->attempt);
  arguments << u"--no-mtime"_s << u"--no-part"_s;
  arguments << u"--newline"_s << u"--progress"_s << u"--progress-template"_s << u"download:"_s + QLatin1String(kProgressPrefix) + u"%(progress._percent_str)s"_s;
  arguments << u"--print"_s << u"after_move:"_s + QLatin1String(kFilePrefix) + u"%(filepath)s"_s;
  arguments << u"-o"_s << job->base_path + u".%(ext)s"_s;
  arguments << YouTubeMusicYtDlp::DownloadUrl(job->song.song_id());

  job->process = new QProcess(this);
  job->process->setProcessChannelMode(QProcess::SeparateChannels);
  QObject::connect(job->process, &QProcess::readyReadStandardOutput, this, [this, job]() { JobOutput(job); });
  QObject::connect(job->process, &QProcess::finished, this, [this, job](const int exit_code, const QProcess::ExitStatus exit_status) { JobFinished(job, exit_code, exit_status); });
  QObject::connect(job->process, &QProcess::errorOccurred, this, [this, job](const QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) JobFailed(job, tr("Could not start yt-dlp (%1).").arg(options_.ytdlp));
  });

  qLog(Debug) << "YouTubeMusic: downloading" << job->song.song_id() << "to" << job->base_path;
  job->process->start(options_.ytdlp, arguments);

}

void YouTubeMusicDownloader::JobOutput(Job *job) {

  if (!job->process) return;
  while (job->process->canReadLine()) {
    const QString line = QString::fromUtf8(job->process->readLine()).trimmed();
    if (line.startsWith(QLatin1String(kFilePrefix))) {
      job->output = line.mid(static_cast<qint64>(qstrlen(kFilePrefix)));
    }
    else if (line.startsWith(QLatin1String(kProgressPrefix))) {
      // " 62.3%"
      bool ok = false;
      const double percent = line.mid(static_cast<qint64>(qstrlen(kProgressPrefix))).remove(u'%').trimmed().toDouble(&ok);
      if (ok) Q_EMIT SongProgress(job->song.song_id(), qBound(0, static_cast<int>(percent), 100));
    }
  }

}

void YouTubeMusicDownloader::JobFinished(Job *job, const int exit_code, const QProcess::ExitStatus exit_status) {

  if (!running_.contains(job) || !job->process) return;

  JobOutput(job);
  const QString line = QString::fromUtf8(job->process->readAllStandardOutput()).trimmed();
  if (line.startsWith(QLatin1String(kFilePrefix))) job->output = line.mid(static_cast<qint64>(qstrlen(kFilePrefix)));
  const QString error_output = QString::fromUtf8(job->process->readAllStandardError()).trimmed();
  job->process->deleteLater();
  job->process = nullptr;

  if (exit_status != QProcess::NormalExit || exit_code != 0) {
    QString error = error_output.split(u'\n').filter(u"ERROR"_s).join(u'\n');
    if (error.isEmpty()) error = tr("yt-dlp exited with code %1.").arg(exit_code);
    // YouTube refused this client's stream (HTTP 403), the next client may work.
    if (YouTubeMusicYtDlp::IsRefusedError(error) && job->attempt + 1 < YouTubeMusicYtDlp::ClientAttempts()) {
      ++job->attempt;
      job->output.clear();
      qLog(Info) << "YouTubeMusic: retrying" << job->song.song_id() << "with another yt-dlp client, attempt" << job->attempt + 1;
      StartJob(job);
      return;
    }
    JobFailed(job, u"%1 - %2: %3"_s.arg(job->song.artist(), job->song.title(), error));
    return;
  }

  QString filename = job->output;
  if (filename.isEmpty() || !QFile::exists(filename)) filename = ExistingFile(job->base_path);
  if (filename.isEmpty()) {
    JobFailed(job, tr("yt-dlp finished, but the downloaded file for %1 was not found.").arg(job->song.title()));
    return;
  }

  TagFile(job, filename);

}

void YouTubeMusicDownloader::TagFile(Job *job, const QString &filename) {

  const bool want_cover = options_.save_cover || options_.embed_cover;
  const QUrl cover_url = job->song.art_automatic();
  const QString cover_key = job->song.album_id().isEmpty() ? cover_url.toString() : job->song.album_id();

  if (!want_cover || !cover_url.isValid() || cover_url.isLocalFile()) {
    TagFileWithCover(job, filename, QByteArray());
    return;
  }

  if (cover_cache_.contains(cover_key)) {
    TagFileWithCover(job, filename, cover_cache_.value(cover_key));
    return;
  }

  QNetworkRequest network_request(cover_url);
  network_request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  network_request.setTransferTimeout(20000);
  QNetworkReply *reply = network_->get(network_request);
  QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, job, filename, cover_key]() {
    reply->deleteLater();
    QByteArray data;
    if (reply->error() == QNetworkReply::NoError) {
      data = reply->readAll();
      cover_cache_.insert(cover_key, data);
    }
    else {
      qLog(Warning) << "YouTubeMusic: could not download cover" << reply->url() << reply->errorString();
    }
    if (running_.contains(job)) TagFileWithCover(job, filename, data);
  });

}

void YouTubeMusicDownloader::TagFileWithCover(Job *job, const QString &filename, const QByteArray &cover_data) {

  const QFileInfo fileinfo(filename);

  if (options_.save_cover && !cover_data.isEmpty() && !job->song.album().isEmpty()) {
    const QString cover_filename = fileinfo.absoluteDir().filePath(u"cover.jpg"_s);
    if (!QFile::exists(cover_filename)) {
      QFile cover_file(cover_filename);
      if (cover_file.open(QIODevice::WriteOnly)) {
        cover_file.write(cover_data);
        cover_file.close();
      }
    }
  }

  Song song = job->song;
  song.set_source(Song::Source::LocalFile);
  song.set_url(QUrl::fromLocalFile(fileinfo.absoluteFilePath()));
  song.set_basefilename(fileinfo.fileName());
  song.set_filetype(Song::FiletypeByExtension(fileinfo.suffix()));
  song.set_art_automatic(QUrl());
  song.set_comment(YouTubeMusicYtDlp::WatchUrl(job->song.song_id()));

  SaveTagsOptions save_tags_options = SaveTagsOption::Tags;
  SaveTagCoverData save_tag_cover_data;
  if (options_.embed_cover && !cover_data.isEmpty()) {
    save_tags_options |= SaveTagsOption::Cover;
    save_tag_cover_data = SaveTagCoverData(cover_data, u"image/jpeg"_s);
  }

  TaggerReplyPtr reply = tagger_client_->WriteFileAsync(fileinfo.absoluteFilePath(), song, save_tags_options, save_tag_cover_data);
  SharedPtr<QMetaObject::Connection> connection = make_shared<QMetaObject::Connection>();
  *connection = QObject::connect(&*reply, &TaggerReply::Finished, this, [this, reply, job, connection]() {
    QObject::disconnect(*connection);
    if (!reply->success()) {
      // The file is still usable, the collection scan reads the tags yt-dlp wrote.
      qLog(Warning) << "YouTubeMusic: could not write tags to" << reply->filename();
    }
    if (running_.contains(job)) {
      ++downloaded_;
      JobDone(job, true);
    }
  });

}

void YouTubeMusicDownloader::JobFailed(Job *job, const QString &error) {

  qLog(Error) << "YouTubeMusic:" << error;
  errors_ << error;
  failed_songs_ << job->song;
  ++failed_;
  if (job->process) {
    QObject::disconnect(job->process, nullptr, this, nullptr);
    job->process->deleteLater();
    job->process = nullptr;
  }
  // Remove a partial file.
  const QString partial = ExistingFile(job->base_path);
  if (!partial.isEmpty() && QFileInfo(partial).size() == 0) QFile::remove(partial);
  JobDone(job, false);

}

void YouTubeMusicDownloader::JobDone(Job *job, const bool success) {

  if (!running_.contains(job)) return;
  Q_EMIT SongFinished(job->song.song_id(), success);
  running_.removeAll(job);
  queued_video_ids_.remove(job->song.song_id());
  delete job;
  ++done_;
  UpdateTask();

  if (running_.isEmpty() && queue_.isEmpty()) {
    BatchFinished();
  }
  else {
    StartJobs();
  }

}

void YouTubeMusicDownloader::UpdateTask() {
  if (task_id_ != -1) task_manager_->SetTaskProgress(task_id_, static_cast<quint64>(done_), static_cast<quint64>(total_));
}

void YouTubeMusicDownloader::BatchFinished() {

  if (task_id_ != -1) task_manager_->SetTaskFinished(task_id_);
  task_id_ = -1;

  qLog(Info) << "YouTubeMusic: downloads finished," << downloaded_ << "downloaded," << skipped_ << "already existed," << failed_ << "failed.";

  if (downloaded_ > 0 && collection_manager_) {
    collection_manager_->IncrementalScan();
  }

  if (!errors_.isEmpty()) {
    QString message = tr("%n song(s) could not be downloaded from YouTube Music.", "", failed_);
    message += u"\n\n"_s + errors_.mid(0, 5).join(u"\n"_s);
    if (failed_songs_.isEmpty()) Q_EMIT Error(YouTubeMusicYtDlp::ExplainError(message));
    else Q_EMIT DownloadsFailed(failed_songs_, YouTubeMusicYtDlp::ExplainError(message));
  }

  Q_EMIT DownloadsFinished(downloaded_, skipped_, failed_);

  total_ = 0;
  done_ = 0;
  downloaded_ = 0;
  skipped_ = 0;
  failed_ = 0;
  errors_.clear();
  failed_songs_.clear();

}
