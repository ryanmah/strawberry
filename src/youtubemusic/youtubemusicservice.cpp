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

#include <QTimer>

#include "core/logging.h"
#include "core/settings.h"
#include "core/urlhandlers.h"
#include "core/networkaccessmanager.h"
#include "youtubemusicservice.h"
#include "youtubemusicurlhandler.h"
#include "youtubemusicrequest.h"
#include "youtubemusicytdlp.h"
#include "youtubemusicdownloader.h"

using std::make_shared;
using namespace Qt::Literals::StringLiterals;
using namespace YouTubeMusicSettings;

const Song::Source YouTubeMusicService::kSource = Song::Source::YouTubeMusic;

namespace {
constexpr int kCacheDays = 7;
}

YouTubeMusicService::YouTubeMusicService(const SharedPtr<TaskManager> task_manager,
                                         const SharedPtr<NetworkAccessManager> network,
                                         const SharedPtr<UrlHandlers> url_handlers,
                                         const SharedPtr<TaggerClient> tagger_client,
                                         const SharedPtr<CollectionManager> collection_manager,
                                         QObject *parent)
    : StreamingService(Song::Source::YouTubeMusic, u"YouTube Music"_s, u"ytmusic"_s, QLatin1String(kSettingsGroup), parent),
      network_(network),
      url_handler_(new YouTubeMusicUrlHandler(task_manager, this)),
      downloader_(new YouTubeMusicDownloader(task_manager, tagger_client, collection_manager, network, this)),
      timer_search_delay_(new QTimer(this)),
      search_delay_(kDefaultSearchDelay),
      artistssearchlimit_(kDefaultArtistsSearchLimit),
      albumssearchlimit_(kDefaultAlbumsSearchLimit),
      songssearchlimit_(kDefaultSongsSearchLimit),
      albums_per_artist_(kDefaultAlbumsPerArtist),
      playback_mode_(kDefaultPlaybackMode),
      pending_search_id_(0),
      next_pending_search_id_(1),
      pending_search_type_(SearchType::Songs),
      search_id_(0),
      next_stream_url_request_id_(0) {

  if (url_handlers) url_handlers->Register(url_handler_);

  timer_search_delay_->setSingleShot(true);
  QObject::connect(timer_search_delay_, &QTimer::timeout, this, &YouTubeMusicService::StartSearch);

  QObject::connect(downloader_, &YouTubeMusicDownloader::Error, this, &YouTubeMusicService::DownloadError);
  QObject::connect(downloader_, &YouTubeMusicDownloader::DownloadsFinished, this, &YouTubeMusicService::DownloadsFinished);
  QObject::connect(downloader_, &YouTubeMusicDownloader::DownloadsFailed, this, &YouTubeMusicService::DownloadsFailed);

  YouTubeMusicService::ReloadSettings();

  YouTubeMusicYtDlp::PruneCache(kCacheDays);

}

YouTubeMusicService::~YouTubeMusicService() {

  stream_url_requests_.clear();

}

void YouTubeMusicService::Exit() {

  CancelSearch();
  downloader_->CancelAll();
  for (const SharedPtr<YouTubeMusicStreamURLRequest> &request : std::as_const(stream_url_requests_)) {
    QObject::disconnect(&*request, nullptr, this, nullptr);
    request->Cancel();
  }
  stream_url_requests_.clear();

  QMetaObject::invokeMethod(this, [this]() { Q_EMIT ExitFinished(); }, Qt::QueuedConnection);

}

void YouTubeMusicService::ReloadSettings() {

  Settings s;
  s.beginGroup(kSettingsGroup);

  search_delay_ = s.value(kSearchDelay, kDefaultSearchDelay).toInt();
  artistssearchlimit_ = s.value(kArtistsSearchLimit, kDefaultArtistsSearchLimit).toInt();
  albumssearchlimit_ = s.value(kAlbumsSearchLimit, kDefaultAlbumsSearchLimit).toInt();
  songssearchlimit_ = s.value(kSongsSearchLimit, kDefaultSongsSearchLimit).toInt();
  albums_per_artist_ = s.value(kAlbumsPerArtist, kDefaultAlbumsPerArtist).toInt();
  playback_mode_ = static_cast<PlaybackMode>(s.value(kPlaybackMode, static_cast<int>(kDefaultPlaybackMode)).toInt());
  ytdlp_ = YouTubeMusicYtDlp::FindExecutable(s.value(kYtDlpPath).toString());
  cookies_from_browser_ = s.value(kCookiesFromBrowser).toString();

  YouTubeMusicDownloader::Options options;
  options.ytdlp = ytdlp_;
  options.common_arguments = YouTubeMusicYtDlp::CommonArguments(cookies_from_browser_);
  options.directory = s.value(kDownloadDirectory).toString();
  options.format = static_cast<DownloadFormat>(s.value(kDownloadFormat, static_cast<int>(kDefaultDownloadFormat)).toInt());
  options.save_cover = s.value(kDownloadSaveCover, kDefaultDownloadSaveCover).toBool();
  options.embed_cover = s.value(kDownloadEmbedCover, kDefaultDownloadEmbedCover).toBool();
  options.concurrent = s.value(kDownloadConcurrent, kDefaultDownloadConcurrent).toInt();

  s.endGroup();

  downloader_->SetOptions(options);

  if (ytdlp_.isEmpty()) {
    qLog(Warning) << "YouTubeMusic: yt-dlp was not found, playing and downloading won't work.";
  }
  else {
    qLog(Debug) << "YouTubeMusic: using yt-dlp" << ytdlp_;
  }

}

int YouTubeMusicService::BrowseAlbum(const QString &browse_id) {

  // A request of its own each time, it deletes itself when answered.
  const int id = next_pending_search_id_++;  // Shares the ids of searches, so answers never mix up.
  YouTubeMusicRequest *request = new YouTubeMusicRequest(this, network_, YouTubeMusicRequest::Type::SearchAlbums, this);
  QObject::connect(request, &YouTubeMusicRequest::AlbumBrowsed, this, &YouTubeMusicService::AlbumBrowsed);
  QObject::connect(request, &YouTubeMusicRequest::AlbumBrowsed, request, &QObject::deleteLater);
  request->BrowseAlbum(id, browse_id);
  return id;

}

int YouTubeMusicService::BrowseArtist(const QString &artist_id) {

  const int id = next_pending_search_id_++;  // Shares the ids of searches, so answers never mix up.
  YouTubeMusicRequest *request = new YouTubeMusicRequest(this, network_, YouTubeMusicRequest::Type::SearchArtists, this);
  QObject::connect(request, &YouTubeMusicRequest::ArtistBrowsed, this, &YouTubeMusicService::ArtistBrowsed);
  QObject::connect(request, &YouTubeMusicRequest::ArtistBrowsed, request, &QObject::deleteLater);
  request->BrowseArtist(id, artist_id);
  return id;

}

int YouTubeMusicService::Search(const QString &text, const SearchType type) {

  pending_search_id_ = next_pending_search_id_;
  pending_search_text_ = text;
  pending_search_type_ = type;

  next_pending_search_id_++;

  if (text.isEmpty()) {
    timer_search_delay_->stop();
    return pending_search_id_;
  }
  timer_search_delay_->setInterval(search_delay_);
  timer_search_delay_->start();

  return pending_search_id_;

}

void YouTubeMusicService::StartSearch() {

  search_id_ = pending_search_id_;

  YouTubeMusicRequest::Type type = YouTubeMusicRequest::Type::SearchSongs;
  switch (pending_search_type_) {
    case SearchType::Artists:
      type = YouTubeMusicRequest::Type::SearchArtists;
      break;
    case SearchType::Albums:
      type = YouTubeMusicRequest::Type::SearchAlbums;
      break;
    case SearchType::Songs:
      type = YouTubeMusicRequest::Type::SearchSongs;
      break;
  }

  // The previous search request is deleted later, so disconnect it, otherwise its results can still arrive and end the new search.
  if (search_request_) {
    QObject::disconnect(&*search_request_, nullptr, this, nullptr);
    search_request_->Cancel();
  }
  search_request_.reset(new YouTubeMusicRequest(this, network_, type));
  QObject::connect(&*search_request_, &YouTubeMusicRequest::Results, this, &YouTubeMusicService::SearchResultsReceived);
  QObject::connect(&*search_request_, &YouTubeMusicRequest::SongsAvailable, this, &YouTubeMusicService::SearchSongsAvailable);
  QObject::connect(&*search_request_, &YouTubeMusicRequest::UpdateStatus, this, &YouTubeMusicService::SearchUpdateStatus);
  QObject::connect(&*search_request_, &YouTubeMusicRequest::ProgressSetMaximum, this, &YouTubeMusicService::SearchProgressSetMaximum);
  QObject::connect(&*search_request_, &YouTubeMusicRequest::UpdateProgress, this, &YouTubeMusicService::SearchUpdateProgress);
  search_request_->Search(search_id_, pending_search_text_);

}

void YouTubeMusicService::CancelSearch() {

  timer_search_delay_->stop();

  if (search_request_) {
    QObject::disconnect(&*search_request_, nullptr, this, nullptr);
    search_request_->Cancel();
    search_request_.reset();
  }

}

void YouTubeMusicService::SearchResultsReceived(const int id, const SongMap &songs, const QString &error) {

  if (id == search_id_) {
    search_request_.reset();
  }
  Q_EMIT SearchResults(id, songs, error);

}

uint YouTubeMusicService::GetStreamURL(const QUrl &url, QString &error) {

  const bool cache = playback_mode_ == PlaybackMode::Cache;
  if (ytdlp_.isEmpty() && !(cache && !YouTubeMusicYtDlp::CachedFile(url.path()).isEmpty())) {
    error = tr("yt-dlp was not found. Install yt-dlp or set its location in the YouTube Music settings.");
    return 0;
  }

  uint id = 0;
  while (id == 0) id = ++next_stream_url_request_id_;

  SharedPtr<YouTubeMusicStreamURLRequest> request = make_shared<YouTubeMusicStreamURLRequest>(ytdlp_, YouTubeMusicYtDlp::CommonArguments(cookies_from_browser_), url, id, cache);
  stream_url_requests_.insert(id, request);
  QObject::connect(&*request, &YouTubeMusicStreamURLRequest::StreamURLFailure, this, &YouTubeMusicService::HandleStreamURLFailure, Qt::QueuedConnection);
  QObject::connect(&*request, &YouTubeMusicStreamURLRequest::StreamURLSuccess, this, &YouTubeMusicService::HandleStreamURLSuccess, Qt::QueuedConnection);
  request->Process();

  return id;

}

void YouTubeMusicService::HandleStreamURLFailure(const uint id, const QUrl &media_url, const QString &error) {

  if (!stream_url_requests_.contains(id)) return;
  const SharedPtr<YouTubeMusicStreamURLRequest> request = stream_url_requests_.take(id);
  QObject::disconnect(&*request, nullptr, this, nullptr);
  QMetaObject::invokeMethod(this, [request]() { Q_UNUSED(request) }, Qt::QueuedConnection);

  Q_EMIT StreamURLFailure(id, media_url, error);

}

void YouTubeMusicService::HandleStreamURLSuccess(const uint id, const QUrl &media_url, const QUrl &stream_url, const Song::FileType filetype, const int samplerate, const int bit_depth, const qint64 duration) {

  if (!stream_url_requests_.contains(id)) return;
  const SharedPtr<YouTubeMusicStreamURLRequest> request = stream_url_requests_.take(id);
  QObject::disconnect(&*request, nullptr, this, nullptr);
  QMetaObject::invokeMethod(this, [request]() { Q_UNUSED(request) }, Qt::QueuedConnection);

  Q_EMIT StreamURLSuccess(id, media_url, stream_url, filetype, samplerate, bit_depth, duration);

}

void YouTubeMusicService::DownloadSongs(const SongList &songs) {

  downloader_->Download(songs);

}
