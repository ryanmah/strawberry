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

namespace RyTunes {

class Sidebar;
class PlayerBar;

// Rearranges the Strawberry main window into the ryTunes layout when the ryTunes Dark theme is active:
// the sidebar on the left, a top bar with back, forward and search, the collection pane and the playlist, and the player bar at the bottom.
// The Strawberry widgets are reused and only moved, so they keep all their behavior, and the classic layout is untouched when the theme is off.
class MainWindowShell : public QObject {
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
  };

  explicit MainWindowShell(QMainWindow *window, Ui_MainWindow *ui, Application *app, const Views &views, const Callbacks &callbacks);
  ~MainWindowShell() override;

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
  void SetCollectionGrouping(const QString &key);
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

  QStringList history_;
  int history_index_;
  bool navigating_;
};

}  // namespace RyTunes

#endif  // RYTUNESMAINWINDOWSHELL_H
