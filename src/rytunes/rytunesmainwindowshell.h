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

#ifndef RYTUNESMAINWINDOWSHELL_H
#define RYTUNESMAINWINDOWSHELL_H

#include <functional>

#include <QObject>
#include <QMap>
#include <QList>
#include <QString>
#include <QStringList>

#include "core/song.h"
#include "collection/collectionmodel.h"
#include "rytunesbrowse.h"

class QMainWindow;
class QMimeData;
class QLineEdit;
class QLabel;
class QToolButton;
class QWidget;
class Application;
class Ui_MainWindow;
class CollectionViewContainer;
class SmartPlaylistsViewContainer;
class AlbumCoverLoaderResult;
class QStackedWidget;

namespace RyTunes {

class Sidebar;
class PlayerBar;
class Library;
class Backdrop;
class BrowsePage;
class AlbumsPage;
class AlbumPage;
class ArtistPage;
class ArtistsPage;
class TracksPage;
class NowPlayingPage;

// Rearranges the Strawberry main window into the ryTunes layout when the ryTunes Dark theme is active:
// the sidebar on the left, a top bar with back, forward and search, the collection pane and the playlist, and the player bar at the bottom.
// The Strawberry widgets are reused and only moved, so they keep all their behavior, and the classic layout is untouched when the theme is off.
class MainWindowShell : public QObject, public BrowseHost {
  Q_OBJECT

 public:
  struct Views {
    QWidget *context = nullptr;
    CollectionViewContainer *collection = nullptr;
    QWidget *queue = nullptr;
    QWidget *playlists = nullptr;
    SmartPlaylistsViewContainer *smart_playlists = nullptr;
    QWidget *files = nullptr;
    QWidget *radios = nullptr;
    QWidget *devices = nullptr;
  };

  struct Callbacks {
    std::function<void(QMimeData*)> add_to_playlist;
    std::function<void()> open_settings;
    std::function<void()> open_output_settings;
    std::function<QMap<Song::Source, QWidget*>()> streaming_views;
    std::function<void(const SongList&)> edit_tags;
    std::function<void(const SongList&)> transcode;
    std::function<void(const SongList&)> organize;
    std::function<void()> cover_manager;
    std::function<void()> open_youtube_settings;
  };

  explicit MainWindowShell(QMainWindow *window, Ui_MainWindow *ui, Application *app, const Views &views, const Callbacks &callbacks);
  ~MainWindowShell() override;

  // BrowseHost
  Application *app() const override { return app_; }
  Library *library() const override { return library_; }
  void PlaySongs(const SongList &songs, const int start, const bool shuffle) override;
  void AppendSongs(const SongList &songs) override;
  void PlayNext(const SongList &songs) override;
  void OpenInNewPlaylist(const SongList &songs, const QString &name) override;
  void EditTags(const SongList &songs) override;
  void Transcode(const SongList &songs) override;
  void Organize(const SongList &songs) override;
  void ShowCoverManager() override;
  void ShowAlbum(const QString &album_key) override;
  void ShowArtist(const QString &name) override;
  void ShowArtistInSplit(const QString &name) override;
  bool HasYouTubeMusic() const override { return youtube_page_ != nullptr; }
  void SearchYouTubeMusic(const QString &text) override;
  void ShowYouTubeAlbum(const QString &browse_id) override;
  void ShowYouTubeArtist(const QString &artist_id) override;

 private Q_SLOTS:
  void ItemActivated(const QString &key);
  void ReloadSmartPlaylists();
  void UpdateStatus();
  void UpdateGroupByLabel(const CollectionModel::Grouping g);
  void SearchTextChanged(const QString &text);
  void CurrentTabChanged(const int index);

 private:
  void BuildLayout();
  void BuildSidebar();
  void SetUpPlaylistArea();
  void SetUpStatusLine();
  void SetUpCollectionPane();
  void ShowView(QWidget *view, const QString &key, const bool record_history = true);
  void ShowPage(BrowsePage *page, const QString &key, const QString &sidebar_key, const bool show_top_bar = true);
  void RecordHistory(const QString &key);
  void Navigate(const int offset);
  void UpdateNavigationButtons();
  void SetPaneVisible(const bool visible);

  QMainWindow *window_;
  Ui_MainWindow *ui_;
  Application *app_;
  Views views_;
  Callbacks callbacks_;

  Sidebar *sidebar_;
  PlayerBar *player_bar_;
  QWidget *top_bar_;
  QToolButton *pane_button_;
  QToolButton *back_button_;
  QToolButton *forward_button_;
  QLineEdit *search_;
  QLabel *status_right_;
  QLabel *group_by_label_;

  Library *library_;
  QStackedWidget *pages_;
  Backdrop *backdrop_;
  AlbumsPage *albums_page_;
  AlbumPage *album_page_;
  ArtistPage *artist_page_;
  ArtistsPage *artists_page_;
  TracksPage *tracks_page_;
  NowPlayingPage *now_playing_page_;
  BrowsePage *youtube_page_;

  QStringList history_;
  int history_index_;
  bool navigating_;
};

}  // namespace RyTunes

#endif  // RYTUNESMAINWINDOWSHELL_H
