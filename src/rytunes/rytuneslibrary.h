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

#ifndef RYTUNESLIBRARY_H
#define RYTUNESLIBRARY_H

#include <QObject>
#include <QList>
#include <QMap>
#include <QHash>
#include <QSet>
#include <QString>
#include <QPixmap>
#include <QTimer>

#include "core/song.h"
#include "covermanager/albumcoverloaderresult.h"

class Application;

namespace RyTunes {

class ArtistInfoFetcher;

// An album of the collection, grouped by album artist and album title.
struct Album {
  QString key;
  QString title;
  QString artist;
  int year = 0;
  SongList songs;  // In disc and track order.
  qint64 length_nanosec = 0;
  qint64 added = 0;  // The newest file time of its songs.
  bool lossless = false;  // Every song is lossless.
  bool from_youtube = false;  // Downloaded from YouTube Music.
  QString FormatText() const;  // "MP3", or "MP3 / FLAC" when mixed.
  QString MetaText() const;  // "2021 · MP3"
};

struct Artist {
  QString name;
  QStringList album_keys;  // By year.
  int track_count = 0;
};

// The collection as albums and artists for the ryTunes browse pages, rebuilt when the collection changes.
// It also loads and caches the album covers the pages draw.
class Library : public QObject {
  Q_OBJECT

 public:
  explicit Library(Application *app, QObject *parent = nullptr);

  const QList<Album> &albums() const { return albums_; }
  // Online info about artists, for the artist pages.
  ArtistInfoFetcher *artist_info();
  const SongList &songs() const { return songs_; }
  const QList<Artist> &artists() const { return artists_; }
  const Album *album(const QString &key) const;
  const Artist *artist(const QString &name) const;
  QList<const Album*> AlbumsOfArtist(const QString &name) const;

  // The cover at this size, a placeholder until it's loaded; CoverLoaded is emitted when it is.
  QPixmap Cover(const QString &album_key, const int size);
  // The loaded cover image, null until it's loaded (asking starts loading it).
  QImage CoverImage(const QString &album_key);
  QImage SongCoverImage(const Song &song);
  // The cover of a song outside the collection (YouTube Music results), keyed by its art URL.
  QPixmap SongCover(const Song &song, const int size);
  static QString SongCoverKey(const Song &song);
  // Whether a YouTube video was downloaded into the collection.
  bool HasYouTubeVideo(const QString &video_id) const { return youtube_ids_.contains(video_id); }
  static QString YouTubeVideoId(const Song &song);
  // A round artist image: the cover of the artist's newest album.
  QPixmap ArtistImage(const QString &name, const int size);

  static QString AlbumKey(const Song &song);
  static bool IsLossless(const Song &song);
  static bool IsFromYouTube(const Song &song);
  static QPixmap Placeholder(const QString &seed, const int size, const bool round = false);

 Q_SIGNALS:
  void Changed();
  void CoverLoaded(const QString &album_key);

 public Q_SLOTS:
  void Reload();

 private Q_SLOTS:
  void ScheduleReload();
  void AlbumCoverLoaded(const quint64 id, const AlbumCoverLoaderResult &result);

 private:
  Application *app_;
  QTimer reload_timer_;
  SongList songs_;
  QList<Album> albums_;
  QHash<QString, int> album_index_;
  QList<Artist> artists_;
  QHash<QString, int> artist_index_;
  QHash<QString, QImage> covers_;  // Loaded covers by album key, at the size they were loaded.
  QSet<QString> no_cover_;
  QHash<quint64, QString> pending_;  // Cover loader id -> album key.
  QHash<QString, QPixmap> scaled_;
  QSet<QString> youtube_ids_;
  ArtistInfoFetcher *artist_info_;  // "key/size/round" -> pixmap.
};

}  // namespace RyTunes

#endif  // RYTUNESLIBRARY_H
