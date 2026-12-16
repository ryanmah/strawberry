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

// Parsers for the YouTube Music "InnerTube" JSON (music.youtube.com/youtubei/v1).
// The response layout follows the structure used by the ytmusicapi project, all functions are pure so they can be tested with saved responses.

#ifndef YOUTUBEMUSICPARSER_H
#define YOUTUBEMUSICPARSER_H

#include <QList>
#include <QString>
#include <QUrl>
#include <QJsonObject>
#include <QJsonArray>

#include "core/song.h"

namespace YouTubeMusicParser {

struct Artist {
  QString name;
  QString id;
};

struct Track {
  QString video_id;
  QString title;
  QList<Artist> artists;
  QString album;
  QString album_id;
  qint64 duration_sec = 0;
  int year = 0;
  int track = 0;
  QUrl thumbnail;
  bool available = true;
};

struct Album {
  QString browse_id;
  QString title;
  QString type;  // "Album", "Single", "EP"
  QList<Artist> artists;
  int year = 0;
  QUrl thumbnail;
  QList<Track> tracks;
};

struct ArtistResult {
  QString browse_id;
  QString name;
  QUrl thumbnail;
};

enum class SearchFilter {
  Songs,
  Albums,
  Artists,
};

// The "params" value of the search request which restricts the results to one type.
QString SearchParams(const SearchFilter filter);

QList<Track> ParseSearchSongs(const QJsonObject &response);
QList<Album> ParseSearchAlbums(const QJsonObject &response);
QList<ArtistResult> ParseSearchArtists(const QJsonObject &response);

// Parses a browse response for an album (browse ID starting with MPRE), the tracks get the album's metadata.
Album ParseAlbumPage(const QJsonObject &response, const QString &browse_id);

// Parses a browse response for an artist (channel ID), returns the album and single stubs, without tracks.
QList<Album> ParseArtistAlbums(const QJsonObject &response);

// Picks the largest thumbnail and asks the image server for a bigger square version when possible.
QUrl BestThumbnail(const QJsonArray &thumbnails, const int size = 544);

qint64 ParseDuration(const QString &text);

QString JoinArtists(const QList<Artist> &artists);

// Converts a parsed track to a song for the search view and the playlist.
Song TrackToSong(const Track &track, const QString &url_scheme, const QString &album_artist = QString());

}  // namespace YouTubeMusicParser

#endif  // YOUTUBEMUSICPARSER_H
