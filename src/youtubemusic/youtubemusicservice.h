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

#ifndef YOUTUBEMUSICSERVICE_H
#define YOUTUBEMUSICSERVICE_H

#include "config.h"

#include <QObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QScopedPointer>

#include "includes/shared_ptr.h"
#include "core/song.h"
#include "youtubemusicparser.h"
#include "streaming/streamingservice.h"
#include "constants/youtubemusicsettings.h"

class QTimer;
class TaskManager;
class UrlHandlers;
class NetworkAccessManager;
class TaggerClient;
class CollectionManager;
class YouTubeMusicUrlHandler;
class YouTubeMusicRequest;
class YouTubeMusicStreamURLRequest;
class YouTubeMusicDownloader;

using YouTubeMusicRequestPtr = QScopedPointer<YouTubeMusicRequest, QScopedPointerDeleteLater>;

// Searches YouTube Music without an account, plays songs with yt-dlp and downloads them into the collection.
class YouTubeMusicService : public StreamingService {
  Q_OBJECT

 public:
  explicit YouTubeMusicService(const SharedPtr<TaskManager> task_manager,
                               const SharedPtr<NetworkAccessManager> network,
                               const SharedPtr<UrlHandlers> url_handlers,
                               const SharedPtr<TaggerClient> tagger_client,
                               const SharedPtr<CollectionManager> collection_manager,
                               QObject *parent = nullptr);
  ~YouTubeMusicService() override;

  static const Song::Source kSource;

  void Exit() override;
  void ReloadSettings() override;

  // No account is needed for searching and playing.
  bool authenticated() const override { return true; }
  bool show_progress() const override { return true; }
  bool enable_refresh_button() const override { return false; }

  int Search(const QString &text, const SearchType type) override;
  // An album's songs or an artist's albums and singles, answered with AlbumBrowsed or ArtistBrowsed with the returned id.
  int BrowseAlbum(const QString &browse_id);
  int BrowseArtist(const QString &artist_id);
  void CancelSearch() override;

  bool can_download() const override { return true; }
  void DownloadSongs(const SongList &songs) override;

  uint GetStreamURL(const QUrl &url, QString &error);

  int search_delay() const { return search_delay_; }
  int artistssearchlimit() const { return artistssearchlimit_; }
  int albumssearchlimit() const { return albumssearchlimit_; }
  int songssearchlimit() const { return songssearchlimit_; }
  int albums_per_artist() const { return albums_per_artist_; }

  QString visitor_data() const { return visitor_data_; }
  void set_visitor_data(const QString &visitor_data) { visitor_data_ = visitor_data; }

  // The path to yt-dlp, or an empty string when it was not found.
  QString ytdlp() const { return ytdlp_; }

  SharedPtr<NetworkAccessManager> network() const { return network_; }

  YouTubeMusicDownloader *downloader() const { return downloader_; }

 Q_SIGNALS:
  void DownloadError(const QString &error);
  void DownloadsFinished(const int downloaded, const int skipped, const int failed);
  void DownloadsFailed(const SongList &songs, const QString &message);
  void AlbumBrowsed(const int id, const YouTubeMusicParser::Album &album, const SongList &songs, const QString &error);
  void ArtistBrowsed(const int id, const QList<YouTubeMusicParser::Album> &albums, const QString &error);

 private Q_SLOTS:
  void StartSearch();
  void SearchResultsReceived(const int id, const SongMap &songs, const QString &error);
  void HandleStreamURLFailure(const uint id, const QUrl &media_url, const QString &error);
  void HandleStreamURLSuccess(const uint id, const QUrl &media_url, const QUrl &stream_url, const Song::FileType filetype, const int samplerate, const int bit_depth, const qint64 duration);

 private:
  const SharedPtr<NetworkAccessManager> network_;
  YouTubeMusicUrlHandler *url_handler_;
  YouTubeMusicDownloader *downloader_;
  QTimer *timer_search_delay_;

  int search_delay_;
  int artistssearchlimit_;
  int albumssearchlimit_;
  int songssearchlimit_;
  int albums_per_artist_;
  YouTubeMusicSettings::PlaybackMode playback_mode_;
  QString ytdlp_;
  QString cookies_from_browser_;
  QString visitor_data_;

  int pending_search_id_;
  int next_pending_search_id_;
  QString pending_search_text_;
  SearchType pending_search_type_;
  int search_id_;
  YouTubeMusicRequestPtr search_request_;

  uint next_stream_url_request_id_;
  QMap<uint, SharedPtr<YouTubeMusicStreamURLRequest>> stream_url_requests_;
};

using YouTubeMusicServicePtr = SharedPtr<YouTubeMusicService>;

#endif  // YOUTUBEMUSICSERVICE_H
