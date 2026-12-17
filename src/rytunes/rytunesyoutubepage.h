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

#ifndef RYTUNESYOUTUBEPAGE_H
#define RYTUNESYOUTUBEPAGE_H

#include <QAbstractTableModel>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <QHash>
#include <QList>
#include <QString>
#include <QTimer>

#include "includes/shared_ptr.h"
#include "core/song.h"
#include "rytunespages.h"

class QLabel;
class QPushButton;
class QVBoxLayout;
class QHBoxLayout;
class YouTubeMusicService;

namespace RyTunes {

// What happens to one YouTube song: nothing yet, waiting, downloading, added to the collection or failed.
struct DownloadState {
  enum class Status { None, Queued, Downloading, Added, Failed };
  Status status = Status::None;
  int percent = 0;
};

class YouTubeResultsModel : public QAbstractTableModel {
  Q_OBJECT

 public:
  enum class Column { Song, Album, Time, Status };
  explicit YouTubeResultsModel(QObject *parent = nullptr);
  void SetSongs(const SongList &songs);
  const SongList &songs() const { return songs_; }
  void UpdateVideo(const QString &video_id);
  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  int columnCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &idx, const int role) const override;
  QVariant headerData(const int section, const Qt::Orientation orientation, const int role) const override;

 private:
  SongList songs_;
};

class YouTubePage;

// The song results: thumbnail, title and artist, album, time and the download status or button.
class YouTubeResultsView : public QTreeView {
  Q_OBJECT

 public:
  explicit YouTubeResultsView(YouTubePage *page, QWidget *parent = nullptr);
  YouTubeResultsModel *results_model() const { return model_; }
  YouTubePage *page() const { return page_; }
  QModelIndex hover_index() const { return hover_; }
  static QRect StatusButtonRect(const QRect &cell);

 protected:
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void leaveEvent(QEvent *e) override;
  void resizeEvent(QResizeEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;

 private:
  YouTubePage *page_;
  YouTubeResultsModel *model_;
  QModelIndex hover_;
};

class YouTubeResultsDelegate : public QStyledItemDelegate {
  Q_OBJECT

 public:
  explicit YouTubeResultsDelegate(YouTubeResultsView *view);
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const override;

 private:
  YouTubeResultsView *view_;
};

// YouTube Music (screen 10): search results for Songs, Albums or Artists, downloads into the collection, and the downloads panel.
class YouTubePage : public BrowsePage {
  Q_OBJECT

 public:
  explicit YouTubePage(BrowseHost *host, SharedPtr<YouTubeMusicService> service, std::function<void()> open_settings, QWidget *parent = nullptr);
  bool can_filter() const override { return true; }
  void SetFilter(const QString &text) override;

  DownloadState State(const Song &song) const;
  void Download(const SongList &songs);
  void Play(const SongList &songs, const int row);

 private Q_SLOTS:
  void StartSearch();
  void SearchResults(const int id, const SongMap &songs, const QString &error);
  void SearchStatus(const int id, const QString &text);
  void JobQueued(const Song &song);
  void JobProgress(const QString &video_id, const int percent);
  void JobFinished(const QString &video_id, const bool success);
  void DownloadError(const QString &error);
  void UpdateDownloadsPanel();

 private:
  enum class Tab { Songs, Albums, Artists };
  void ShowResults();
  QWidget *AlbumCard(const SongList &songs, QWidget *parent);
  QWidget *AlbumSectionWidget(const SongList &songs, QWidget *parent);
  QList<SongList> GroupByAlbum(const SongList &songs) const;
  SongList VisibleSongs() const;
  void UpdateSaveSettings();

 private:
  SharedPtr<YouTubeMusicService> service_;
  std::function<void()> open_settings_;
  Tab tab_;
  bool hide_downloads_;
  QString query_;
  int search_id_;
  SongList results_;
  QTimer search_timer_;
  QHash<QString, DownloadState> states_;  // By video id.
  QList<Song> download_list_;  // Newest first, for the panel.

  QLabel *title_;
  QLabel *status_;
  QWidget *cards_;
  QHBoxLayout *cards_layout_;
  YouTubeResultsView *results_view_;
  QWidget *sections_;
  QVBoxLayout *sections_layout_;
  QWidget *results_holder_;

  QLabel *downloads_counts_;
  QVBoxLayout *downloads_layout_;
  QLabel *download_error_;
  QLabel *setting_format_;
  QLabel *setting_directory_;
};

}  // namespace RyTunes

#endif  // RYTUNESYOUTUBEPAGE_H
