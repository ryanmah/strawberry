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

#ifndef RYTUNESBROWSE_H
#define RYTUNESBROWSE_H

#include <QAbstractTableModel>
#include <QAbstractListModel>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QListView>
#include <QPushButton>
#include <QToolButton>
#include <QLabel>
#include <QList>
#include <QString>
#include <QUrl>

#include "core/song.h"

class Application;
class QMenu;
class QHBoxLayout;

namespace RyTunes {

class Library;

// What the browse pages ask of the main window: playing, adding to playlists, the song dialogs and moving between pages.
class BrowseHost {
 public:
  virtual ~BrowseHost() = default;
  virtual Application *app() const = 0;
  virtual Library *library() const = 0;
  // Replaces the current playlist with the songs and plays from start (an index into songs), or shuffled.
  virtual void PlaySongs(const SongList &songs, const int start, const bool shuffle) = 0;
  virtual void AppendSongs(const SongList &songs) = 0;
  virtual void PlayNext(const SongList &songs) = 0;
  virtual void OpenInNewPlaylist(const SongList &songs, const QString &name) = 0;
  virtual void EditTags(const SongList &songs) = 0;
  virtual void Transcode(const SongList &songs) = 0;
  virtual void Organize(const SongList &songs) = 0;
  virtual void ShowCoverManager() = 0;
  virtual void ShowAlbum(const QString &album_key) = 0;
  virtual void ShowArtist(const QString &name) = 0;
  virtual void ShowArtistInSplit(const QString &name) = 0;
  // YouTube Music: search, an album page (browse ID) or an artist's discography (channel ID).
  virtual bool HasYouTubeMusic() const = 0;
  virtual void SearchYouTubeMusic(const QString &text) = 0;
  virtual void ShowYouTubeAlbum(const QString &browse_id) = 0;
  virtual void ShowYouTubeArtist(const QString &artist_id) = 0;
};

// Small building blocks shared by the pages.
namespace Kit {
QLabel *Overline(const QString &text, QWidget *parent);
QLabel *Label(const QString &text, const int px, const QFont::Weight weight, const QString &object_name, QWidget *parent);
QPushButton *Pill(const QString &text, QWidget *parent, const QString &icon = QString(), const bool primary = false);
QToolButton *CircleButton(const QString &icon, const QString &tooltip, const int size, QWidget *parent);
QString QualityText(const Song &song);
QString CountText(const int albums, const int tracks, const qint64 length_nanosec);
}  // namespace Kit

// The song actions menu: play, play next, add to playlist, open in new playlist, edit, transcode, organize, go to album / artist.
QMenu *SongActionsMenu(BrowseHost *host, const SongList &songs, QWidget *parent, const QString &playlist_name = QString());

// A table of songs (album tracks, top tracks, all tracks) drawn like the ryTunes design: no grid, 36px rows, the playing row in accent with bars.
class TrackTableModel : public QAbstractTableModel {
  Q_OBJECT

 public:
  enum class Column { Number, Title, Artist, Album, Year, Quality, Heart, Time };
  explicit TrackTableModel(const QList<Column> &columns, QObject *parent = nullptr);

  void SetSongs(const SongList &songs);
  const SongList &songs() const { return songs_; }
  Column column(const int section) const { return columns_.value(section); }
  const QList<Column> &columns() const { return columns_; }
  // How the number column numbers: the track number, or the position in the list.
  void SetNumberByPosition(const bool by_position) { number_by_position_ = by_position; }
  void SetShowThumbnails(const bool show) { show_thumbnails_ = show; }
  bool show_thumbnails() const { return show_thumbnails_; }

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  int columnCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &idx, const int role) const override;
  QVariant headerData(const int section, const Qt::Orientation orientation, const int role) const override;
  Qt::ItemFlags flags(const QModelIndex &idx) const override;
  QMimeData *mimeData(const QModelIndexList &indexes) const override;
  QStringList mimeTypes() const override;

 private:
  QList<Column> columns_;
  SongList songs_;
  bool number_by_position_;
  bool show_thumbnails_;
};

class TrackTable : public QTreeView {
  Q_OBJECT

 public:
  explicit TrackTable(BrowseHost *host, const QList<TrackTableModel::Column> &columns, QWidget *parent = nullptr);

  TrackTableModel *track_model() const { return model_; }
  void SetSongs(const SongList &songs);
  // Grows to show every row, for tables inside a scrolling page.
  void SetFitToContents(const bool fit);
  SongList SelectedSongs() const;
  bool IsCurrent(const Song &song) const;
  QPixmap Thumbnail(const Song &song, const int size) const;
  bool is_playing() const { return playing_; }
  void SetPlaylistName(const QString &name) { playlist_name_ = name; }
  void ScrollToLetter(const QChar letter);

  QSize sizeHint() const override;

 Q_SIGNALS:
  void SongActivated(const int row);

 protected:
  void contextMenuEvent(QContextMenuEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void resizeEvent(QResizeEvent *e) override;

 private Q_SLOTS:
  void CurrentSongChanged(const Song &song);
  void UpdateColumnWidths();

 private:
  BrowseHost *host_;
  TrackTableModel *model_;
  bool fit_;
  QUrl current_url_;
  bool playing_;
  QString playlist_name_;
};

class TrackTableDelegate : public QStyledItemDelegate {
  Q_OBJECT

 public:
  explicit TrackTableDelegate(TrackTable *table);
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const override;

 private:
  TrackTable *table_;
};

// The album grid: square covers with title, artist and "year · format", a play button on hover.
class AlbumGridModel : public QAbstractListModel {
  Q_OBJECT

 public:
  enum Role { Role_Key = Qt::UserRole + 1, Role_Artist, Role_Meta };
  explicit AlbumGridModel(QObject *parent = nullptr);
  void SetAlbums(const QStringList &keys, Library *library);
  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &idx, const int role) const override;
  QModelIndex IndexOf(const QString &key) const;

 private:
  QStringList keys_;
  Library *library_;
};

class AlbumGrid : public QListView {
  Q_OBJECT

 public:
  explicit AlbumGrid(BrowseHost *host, QWidget *parent = nullptr);
  void SetAlbums(const QStringList &keys);
  void SetFitToContents(const bool fit);  // For grids inside a scrolling page.
  void SetMaxColumns(const int columns) { max_columns_ = columns; UpdateGrid(); }
  int cover_size() const { return cover_size_; }
  QModelIndex hover_index() const { return hover_index_; }
  QSize sizeHint() const override;

 protected:
  void resizeEvent(QResizeEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void leaveEvent(QEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;

 private:
  void UpdateGrid();
  QRect PlayButtonRect(const QRect &item_rect) const;

 private:
  BrowseHost *host_;
  AlbumGridModel *model_;
  int cover_size_;
  int max_columns_;
  bool fit_;
  QModelIndex hover_index_;
};

class AlbumGridDelegate : public QStyledItemDelegate {
  Q_OBJECT

 public:
  explicit AlbumGridDelegate(AlbumGrid *grid, Library *library);
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const override;

 private:
  AlbumGrid *grid_;
  Library *library_;
};

}  // namespace RyTunes

#endif  // RYTUNESBROWSE_H
