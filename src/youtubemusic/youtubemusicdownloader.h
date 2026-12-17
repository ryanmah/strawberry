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

#ifndef YOUTUBEMUSICDOWNLOADER_H
#define YOUTUBEMUSICDOWNLOADER_H

#include <QObject>
#include <QList>
#include <QQueue>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QProcess>

#include "includes/shared_ptr.h"
#include "core/song.h"
#include "constants/youtubemusicsettings.h"

class QNetworkReply;
class TaskManager;
class TaggerClient;
class CollectionManager;
class NetworkAccessManager;

// Downloads songs with yt-dlp into the collection directory, tags them with the YouTube Music metadata and starts a collection scan.
class YouTubeMusicDownloader : public QObject {
  Q_OBJECT

 public:
  explicit YouTubeMusicDownloader(const SharedPtr<TaskManager> task_manager,
                                  const SharedPtr<TaggerClient> tagger_client,
                                  const SharedPtr<CollectionManager> collection_manager,
                                  const SharedPtr<NetworkAccessManager> network,
                                  QObject *parent = nullptr);
  ~YouTubeMusicDownloader() override;

  struct Options {
    QString ytdlp;
    QStringList common_arguments;
    QString directory;
    YouTubeMusicSettings::DownloadFormat format = YouTubeMusicSettings::kDefaultDownloadFormat;
    bool save_cover = true;
    bool embed_cover = true;
    int concurrent = 2;
  };
  void SetOptions(const Options &options) { options_ = options; }

  void Download(const SongList &songs);
  const Options &options() const { return options_; }
  // Where songs are saved: the set directory, or the first collection directory.
  QString DownloadDirectory() const;
  void CancelAll();

  // The path without extension for a downloaded song, relative to the download directory, public for the tests.
  static QString RelativeBasePath(const Song &song);
  static QString SanitizeFilename(QString name);

 Q_SIGNALS:
  void Error(const QString &error);
  void DownloadsFinished(const int downloaded, const int skipped, const int failed);
  // The songs of the batch that failed, with the explained error message, so they can be retried.
  void DownloadsFailed(const SongList &songs, const QString &message);
  // Per song, by video id, for the ryTunes downloads panel.
  void SongQueued(const Song &song);
  void SongProgress(const QString &video_id, const int percent);
  void SongFinished(const QString &video_id, const bool success);

 private:
  struct Job {
    Song song;
    QString base_path;  // Absolute path without extension.
    QProcess *process = nullptr;
    QString output;
    int attempt = 0;  // Which yt-dlp client is tried, see YouTubeMusicYtDlp::ClientArguments().
  };

  void StartJobs();
  void StartJob(Job *job);
  void JobOutput(Job *job);
  void JobFinished(Job *job, const int exit_code, const QProcess::ExitStatus exit_status);
  void JobFailed(Job *job, const QString &error);
  void TagFile(Job *job, const QString &filename);
  void TagFileWithCover(Job *job, const QString &filename, const QByteArray &cover_data);
  void JobDone(Job *job, const bool success);
  void UpdateTask();
  void BatchFinished();

  static QString ExistingFile(const QString &base_path);

  const SharedPtr<TaskManager> task_manager_;
  const SharedPtr<TaggerClient> tagger_client_;
  const SharedPtr<CollectionManager> collection_manager_;
  const SharedPtr<NetworkAccessManager> network_;
  Options options_;

  QQueue<Job*> queue_;
  QList<Job*> running_;
  QSet<QString> queued_video_ids_;
  QMap<QString, QByteArray> cover_cache_;

  int task_id_;
  int total_;
  int done_;
  int downloaded_;
  int skipped_;
  int failed_;
  QStringList errors_;
  SongList failed_songs_;
};

#endif  // YOUTUBEMUSICDOWNLOADER_H
