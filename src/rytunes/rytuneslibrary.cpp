/*
 * ryTunes, a fork of Strawberry Music Player
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <algorithm>

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QImage>
#include <QStringList>
#include <QRegularExpression>

#include "core/application.h"
#include "collection/collectionbackend.h"
#include "covermanager/albumcoverloader.h"
#include "covermanager/albumcoverloaderoptions.h"

#include "rytuneslibrary.h"
#include "rytunesartistinfo.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kCoverLoadSize = 480;

bool SongLessThan(const Song &a, const Song &b) {
  if (a.disc() != b.disc()) return a.disc() < b.disc();
  if (a.track() != b.track()) return a.track() < b.track();
  return a.url().toString() < b.url().toString();
}

}  // namespace

QString Album::FormatText() const {

  QStringList formats;
  for (const Song &song : songs) {
    const QString format = Song::ExtensionForFiletype(song.filetype()).toUpper();
    if (!format.isEmpty() && !formats.contains(format)) formats << format;
  }
  return formats.join(u" / "_s);

}

QString Album::MetaText() const {

  QStringList parts;
  if (year > 0) parts << QString::number(year);
  const QString format = FormatText();
  if (!format.isEmpty()) parts << format;
  return parts.join(u" · "_s);

}

Library::Library(Application *app, QObject *parent) : QObject(parent), app_(app), artist_info_(nullptr) {

  // Collection changes come in bursts while scanning, they're collected into one reload.
  reload_timer_.setSingleShot(true);
  reload_timer_.setInterval(400);
  QObject::connect(&reload_timer_, &QTimer::timeout, this, &Library::Reload);

  CollectionBackend *backend = &*app_->collection_backend();
  QObject::connect(backend, &CollectionBackend::SongsAdded, this, &Library::ScheduleReload);
  QObject::connect(backend, &CollectionBackend::SongsChanged, this, &Library::ScheduleReload);
  QObject::connect(backend, &CollectionBackend::SongsDeleted, this, &Library::ScheduleReload);
  QObject::connect(backend, &CollectionBackend::SongsStatisticsChanged, this, &Library::ScheduleReload);
  QObject::connect(backend, &CollectionBackend::SongsRatingChanged, this, &Library::ScheduleReload);
  QObject::connect(backend, &CollectionBackend::DatabaseReset, this, &Library::ScheduleReload);
  QObject::connect(&*app_->albumcover_loader(), &AlbumCoverLoader::AlbumCoverLoaded, this, &Library::AlbumCoverLoaded);

  Reload();

}

void Library::ScheduleReload() { reload_timer_.start(); }

ArtistInfoFetcher *Library::artist_info() {
  if (!artist_info_) artist_info_ = new ArtistInfoFetcher(app_->network(), this);
  return artist_info_;
}

QString Library::AlbumKey(const Song &song) {
  return song.effective_albumartist().toLower() + u'\x1f' + song.album().toLower();
}

bool Library::IsLossless(const Song &song) {

  switch (song.filetype()) {
    case Song::FileType::FLAC:
    case Song::FileType::OggFlac:
    case Song::FileType::WAV:
    case Song::FileType::AIFF:
    case Song::FileType::ALAC:
    case Song::FileType::WavPack:
    case Song::FileType::APE:
    case Song::FileType::TrueAudio:
    case Song::FileType::DSF:
    case Song::FileType::DSDIFF:
      return true;
    default:
      return false;
  }

}

bool Library::IsFromYouTube(const Song &song) {
  // YouTubeMusicDownloader writes the watch URL to the comment of the files it downloads.
  return song.comment().contains("youtube.com/watch"_L1) || song.comment().contains("youtu.be/"_L1);
}

void Library::Reload() {

  // The query runs on this thread with its own database connection, like other synchronous CollectionBackend calls.
  songs_ = app_->collection_backend()->GetAllSongs();
  songs_.erase(std::remove_if(songs_.begin(), songs_.end(), [](const Song &song) { return song.unavailable(); }), songs_.end());

  youtube_ids_.clear();
  for (const Song &song : std::as_const(songs_)) {
    const QString video_id = YouTubeVideoId(song);
    if (!video_id.isEmpty()) youtube_ids_.insert(video_id);
  }

  albums_.clear();
  album_index_.clear();
  for (const Song &song : std::as_const(songs_)) {
    const QString key = AlbumKey(song);
    auto it = album_index_.find(key);
    if (it == album_index_.end()) {
      Album album;
      album.key = key;
      album.title = song.album().isEmpty() ? tr("Unknown album") : song.album();
      album.artist = song.effective_albumartist().isEmpty() ? tr("Unknown artist") : song.effective_albumartist();
      album.lossless = true;
      album.from_youtube = true;
      it = album_index_.insert(key, static_cast<int>(albums_.count()));
      albums_ << album;
    }
    Album &album = albums_[it.value()];
    album.songs << song;
    album.length_nanosec += qMax(0LL, song.length_nanosec());
    album.added = qMax(album.added, song.ctime());
    if (song.year() > 0 && (album.year == 0 || song.year() < album.year)) album.year = song.year();
    album.lossless = album.lossless && IsLossless(song);
    album.from_youtube = album.from_youtube && IsFromYouTube(song);
  }
  for (Album &album : albums_) {
    std::stable_sort(album.songs.begin(), album.songs.end(), SongLessThan);
  }
  // Artist A–Z, then by year.
  std::stable_sort(albums_.begin(), albums_.end(), [](const Album &a, const Album &b) {
    const int artist = QString::localeAwareCompare(a.artist, b.artist);
    if (artist != 0) return artist < 0;
    if (a.year != b.year) return a.year < b.year;
    return QString::localeAwareCompare(a.title, b.title) < 0;
  });
  album_index_.clear();
  for (int i = 0; i < albums_.count(); ++i) album_index_.insert(albums_[i].key, i);

  artists_.clear();
  artist_index_.clear();
  for (const Album &album : std::as_const(albums_)) {
    auto it = artist_index_.find(album.artist.toLower());
    if (it == artist_index_.end()) {
      Artist artist;
      artist.name = album.artist;
      it = artist_index_.insert(album.artist.toLower(), static_cast<int>(artists_.count()));
      artists_ << artist;
    }
    Artist &artist = artists_[it.value()];
    artist.album_keys << album.key;
    artist.track_count += static_cast<int>(album.songs.count());
  }

  // Covers may have changed with the songs, they're loaded again when drawn. Covers of YouTube results stay.
  for (auto it = covers_.begin(); it != covers_.end();) {
    if (it.key().startsWith(u"song:"_s)) ++it;
    else it = covers_.erase(it);
  }
  no_cover_.clear();
  scaled_.clear();
  pending_.clear();

  Q_EMIT Changed();

}

const Album *Library::album(const QString &key) const {
  const auto it = album_index_.constFind(key);
  return it == album_index_.constEnd() ? nullptr : &albums_[it.value()];
}

const Artist *Library::artist(const QString &name) const {
  const auto it = artist_index_.constFind(name.toLower());
  return it == artist_index_.constEnd() ? nullptr : &artists_[it.value()];
}

QList<const Album*> Library::AlbumsOfArtist(const QString &name) const {

  QList<const Album*> albums;
  if (const Artist *a = artist(name)) {
    for (const QString &key : a->album_keys) {
      if (const Album *al = album(key)) albums << al;
    }
  }
  return albums;

}

QPixmap Library::Placeholder(const QString &seed, const int size, const bool round) {

  // A dark gradient tinted by the name, so albums without covers are still told apart.
  const size_t hash = qHash(seed);
  const QColor base = QColor::fromHsv(static_cast<int>(hash % 360), 90, 70);
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  QLinearGradient gradient(0, 0, size, size);
  gradient.setColorAt(0, base.lighter(130));
  gradient.setColorAt(1, Theme::Color::kCard);
  QPainterPath path;
  if (round) path.addEllipse(QRectF(0, 0, size, size));
  else path.addRoundedRect(QRectF(0, 0, size, size), 4, 4);
  painter.fillPath(path, gradient);
  return pixmap;

}

QPixmap Library::Cover(const QString &album_key, const int size) {

  const QString cache_key = album_key + u'/' + QString::number(size);
  if (const auto it = scaled_.constFind(cache_key); it != scaled_.constEnd()) return it.value();

  const Album *a = album(album_key);
  if (const auto it = covers_.constFind(album_key); it != covers_.constEnd()) {
    QPixmap pixmap = QPixmap::fromImage(it.value().scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    scaled_.insert(cache_key, pixmap);
    return pixmap;
  }

  if (a && !a->songs.isEmpty() && !no_cover_.contains(album_key) && !pending_.values().contains(album_key)) {
    AlbumCoverLoaderOptions options(AlbumCoverLoaderOptions::Option::ScaledImage, QSize(kCoverLoadSize, kCoverLoadSize), 1.0, AlbumCoverLoaderOptions::LoadTypes());
    const quint64 id = app_->albumcover_loader()->LoadImageAsync(options, a->songs.first());
    pending_.insert(id, album_key);
  }

  QPixmap placeholder = Placeholder(a ? a->title + a->artist : album_key, size);
  if (no_cover_.contains(album_key)) scaled_.insert(cache_key, placeholder);
  return placeholder;

}

QImage Library::CoverImage(const QString &album_key) {
  if (const auto it = covers_.constFind(album_key); it != covers_.constEnd()) return it.value();
  Cover(album_key, 64);  // Starts loading it.
  return QImage();
}

QImage Library::SongCoverImage(const Song &song) {
  const QString key = SongCoverKey(song);
  if (const auto it = covers_.constFind(key); it != covers_.constEnd()) return it.value();
  SongCover(song, 64);
  return QImage();
}

QString Library::YouTubeVideoId(const Song &song) {

  // The downloader writes https://music.youtube.com/watch?v=ID to the comment.
  const QString comment = song.comment();
  const qsizetype pos = comment.indexOf("watch?v="_L1);
  if (pos < 0) return QString();
  QString id = comment.mid(pos + 8);
  const qsizetype end = id.indexOf(QRegularExpression(u"[^A-Za-z0-9_-]"_s));
  if (end >= 0) id.truncate(end);
  return id;

}

QString Library::SongCoverKey(const Song &song) {
  const QUrl url = song.art_automatic().isEmpty() ? song.art_manual() : song.art_automatic();
  return u"song:"_s + (url.isEmpty() ? song.album() + song.artist() : url.toString());
}

QPixmap Library::SongCover(const Song &song, const int size) {

  const QString key = SongCoverKey(song);
  const QString cache_key = key + u'/' + QString::number(size);
  if (const auto it = scaled_.constFind(cache_key); it != scaled_.constEnd()) return it.value();
  if (const auto it = covers_.constFind(key); it != covers_.constEnd()) {
    QPixmap pixmap = QPixmap::fromImage(it.value().scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    scaled_.insert(cache_key, pixmap);
    return pixmap;
  }
  if (!no_cover_.contains(key) && !pending_.values().contains(key) && (!song.art_automatic().isEmpty() || !song.art_manual().isEmpty())) {
    AlbumCoverLoaderOptions options(AlbumCoverLoaderOptions::Option::ScaledImage, QSize(kCoverLoadSize, kCoverLoadSize), 1.0, AlbumCoverLoaderOptions::LoadTypes());
    pending_.insert(app_->albumcover_loader()->LoadImageAsync(options, song), key);
  }
  return Placeholder(song.album() + song.artist(), size);

}

QPixmap Library::ArtistImage(const QString &name, const int size) {

  const QString cache_key = u"artist/"_s + name.toLower() + u'/' + QString::number(size);
  if (const auto it = scaled_.constFind(cache_key); it != scaled_.constEnd()) return it.value();

  const QList<const Album*> albums = AlbumsOfArtist(name);
  if (albums.isEmpty()) return Placeholder(name, size, true);
  const QString album_key = albums.last()->key;
  const bool loaded = covers_.contains(album_key);
  const QPixmap cover = Cover(album_key, size);

  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  QPainterPath path;
  path.addEllipse(QRectF(0, 0, size, size));
  painter.setClipPath(path);
  painter.drawPixmap(0, 0, cover);
  painter.end();
  if (loaded) scaled_.insert(cache_key, pixmap);
  return pixmap;

}

void Library::AlbumCoverLoaded(const quint64 id, const AlbumCoverLoaderResult &result) {

  if (!pending_.contains(id)) return;
  const QString album_key = pending_.take(id);
  if (result.success && !result.image_scaled.isNull()) {
    covers_.insert(album_key, result.image_scaled);
  }
  else {
    no_cover_.insert(album_key);
  }
  // Drop the placeholders cached for this album.
  for (auto it = scaled_.begin(); it != scaled_.end();) {
    if (it.key().startsWith(album_key + u'/') || it.key().startsWith(u"artist/"_s)) it = scaled_.erase(it);
    else ++it;
  }
  Q_EMIT CoverLoaded(album_key);

}

}  // namespace RyTunes
