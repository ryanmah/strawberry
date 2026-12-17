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

#include <QAction>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMimeData>
#include <QPushButton>
#include <QSplitter>
#include <QTabBar>
#include <QToolButton>
#include <QTimeLine>
#include <QTimer>

#include "ui_mainwindow.h"
#include "core/application.h"
#include "core/player.h"
#include "core/settings.h"
#include "core/mimedata.h"
#include "collection/collectionmanager.h"
#include "collection/collectionmodel.h"
#include "collection/savedgroupingmanager.h"
#include "collection/collectionfilterwidget.h"
#include "collection/collectionviewcontainer.h"
#include "collection/collectionfilterwidget.h"
#include "covermanager/currentalbumcoverloader.h"
#include "playlist/playlist.h"
#include "playlist/playlistmanager.h"
#include "playlist/playlistcontainer.h"
#include "playlist/playlistview.h"
#include "playlist/playlistheader.h"
#include "playlist/playlistsequence.h"
#include "smartplaylists/smartplaylistsviewcontainer.h"
#include "smartplaylists/smartplaylistsview.h"
#include "widgets/fancytabwidget.h"
#include "rytunestheme.h"
#include "rytunessidebar.h"
#include "rytunesplayerbar.h"
#include "rytunesmainwindowshell.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr char kSettingsGroup[] = "ryTunes";
constexpr char kSidebarCollapsed[] = "sidebar_collapsed";
constexpr char kCurrentItem[] = "current_item";

QToolButton *TopBarButton(QWidget *parent, const QString &icon, const QString &tooltip) {

  QToolButton *button = new QToolButton(parent);
  button->setObjectName(u"rtRoundButton"_s);
  QIcon qicon;
  qicon.addFile(Theme::IconPath(icon), QSize(20, 20), QIcon::Normal);
  qicon.addFile(Theme::IconPath(icon + u"-active"_s), QSize(20, 20), QIcon::Active);
  qicon.addFile(Theme::IconPath(icon), QSize(20, 20), QIcon::Disabled);
  button->setIcon(qicon);
  button->setIconSize(QSize(18, 18));
  button->setFixedSize(34, 34);
  button->setToolTip(tooltip);
  button->setAccessibleName(tooltip);
  button->setFocusPolicy(Qt::TabFocus);
  return button;

}

QString SmartPlaylistIcon(const QString &name) {

  const QString lower = name.toLower();
  if (lower.contains("newest"_L1) || lower.contains("recent"_L1) || lower.contains("last"_L1)) return u"smart-newest"_s;
  if (lower.contains("most"_L1) || lower.contains("top"_L1)) return u"smart-most-played"_s;
  if (lower.contains("never"_L1)) return u"smart-never-played"_s;
  if (lower.contains("favo"_L1) || lower.contains("love"_L1) || lower.contains("rated"_L1)) return u"smart-favourite"_s;
  return u"smart-default"_s;

}

}  // namespace

MainWindowShell::MainWindowShell(QMainWindow *window, Ui_MainWindow *ui, Application *app, const Views &views, const Callbacks &callbacks)
    : QObject(window),
      window_(window),
      ui_(ui),
      app_(app),
      views_(views),
      callbacks_(callbacks),
      sidebar_(nullptr),
      player_bar_(nullptr),
      top_bar_(nullptr),
      pane_button_(nullptr),
      back_button_(nullptr),
      forward_button_(nullptr),
      search_(nullptr),
      status_right_(nullptr),
      group_by_label_(nullptr),
      history_index_(-1),
      navigating_(false) {

  BuildSidebar();
  BuildLayout();
  SetUpPlaylistArea();
  SetUpStatusLine();
  SetUpCollectionPane();

  Settings s;
  s.beginGroup(kSettingsGroup);
  sidebar_->SetCollapsed(s.value(kSidebarCollapsed, false).toBool());
  const QString current_item = s.value(kCurrentItem, u"home"_s).toString();
  s.endGroup();

  QObject::connect(ui_->tabs, &FancyTabWidget::CurrentTabChanged, this, &MainWindowShell::CurrentTabChanged);
  // Smart playlists open a new playlist rather than a page, and older builds could save "settings".
  ItemActivated(current_item.startsWith("smart:"_L1) || current_item == "settings"_L1 ? u"home"_s : current_item);

}

MainWindowShell::~MainWindowShell() {

  Settings s;
  s.beginGroup(kSettingsGroup);
  s.setValue(kSidebarCollapsed, sidebar_->collapsed());
  s.setValue(kCurrentItem, sidebar_->current());
  s.endGroup();

}

void MainWindowShell::BuildSidebar() {

  sidebar_ = new Sidebar(window_);
  sidebar_->AddItem(u"home"_s, tr("Home"), u"home"_s);
  sidebar_->AddItem(u"youtubemusic"_s, tr("YouTube Music"), u"youtube"_s);
  sidebar_->AddItem(u"radios"_s, tr("Radios"), u"radio"_s);
  // Other streaming services enabled in the settings, like Tidal or Subsonic, get an item too.
  sidebar_->AddSection(tr("My collection"));
  sidebar_->AddItem(u"playlists"_s, tr("Playlists"), u"playlists"_s);
  sidebar_->AddItem(u"albums"_s, tr("Albums"), u"albums"_s);
  sidebar_->AddItem(u"tracks"_s, tr("Tracks"), u"tracks"_s);
  sidebar_->AddItem(u"artists"_s, tr("Artists"), u"artists"_s);
  sidebar_->AddItem(u"files"_s, tr("Files"), u"files"_s);
  sidebar_->AddItem(u"devices"_s, tr("Devices"), u"devices"_s);

  const QMap<Song::Source, QWidget*> streaming_views = callbacks_.streaming_views();
  sidebar_->SetItemVisible(u"youtubemusic"_s, streaming_views.contains(Song::Source::YouTubeMusic));
  bool other_section = false;
  for (auto it = streaming_views.cbegin(); it != streaming_views.cend(); ++it) {
    if (it.key() == Song::Source::YouTubeMusic) continue;
    if (!other_section) {
      sidebar_->AddSection(tr("Streaming"));
      other_section = true;
    }
    sidebar_->AddItem(u"streaming:"_s + Song::TextForSource(it.key()), Song::DescriptionForSource(it.key()), u"youtube"_s);
  }

  ReloadSmartPlaylists();
  if (views_.smart_playlists) {
    QAbstractItemModel *model = views_.smart_playlists->view()->model();
    QObject::connect(model, &QAbstractItemModel::rowsInserted, this, &MainWindowShell::ReloadSmartPlaylists);
    QObject::connect(model, &QAbstractItemModel::rowsRemoved, this, &MainWindowShell::ReloadSmartPlaylists);
    QObject::connect(model, &QAbstractItemModel::dataChanged, this, &MainWindowShell::ReloadSmartPlaylists);
    QObject::connect(model, &QAbstractItemModel::modelReset, this, &MainWindowShell::ReloadSmartPlaylists);
  }

  QObject::connect(sidebar_, &Sidebar::ItemActivated, this, &MainWindowShell::ItemActivated);
  QObject::connect(sidebar_, &Sidebar::SettingsClicked, this, [this]() { if (callbacks_.open_settings) callbacks_.open_settings(); });

}

void MainWindowShell::BuildLayout() {

  // Strawberry's tab bar is replaced by the sidebar, the tab widget only shows the current page in the collection pane.
  ui_->tabs->tabBar()->hide();
  ui_->sidebar_layout->setObjectName(u"rtCollectionPane"_s);
  ui_->sidebar_layout->setAttribute(Qt::WA_StyledBackground, true);
  ui_->sidebar_layout->setMinimumWidth(220);

  // Top bar: pane toggle, back, forward, search.
  top_bar_ = new QWidget(window_);
  top_bar_->setObjectName(u"rtTopBar"_s);
  top_bar_->setAttribute(Qt::WA_StyledBackground, true);
  top_bar_->setFixedHeight(72);
  QHBoxLayout *top_layout = new QHBoxLayout(top_bar_);
  top_layout->setContentsMargins(24, 0, 24, 0);
  top_layout->setSpacing(10);
  pane_button_ = TopBarButton(top_bar_, u"pane"_s, tr("Show or hide the side pane"));
  pane_button_->setCheckable(true);
  pane_button_->setChecked(ui_->action_toggle_show_sidebar->isChecked());
  back_button_ = TopBarButton(top_bar_, u"back"_s, tr("Back"));
  forward_button_ = TopBarButton(top_bar_, u"forward"_s, tr("Forward"));
  search_ = new QLineEdit(top_bar_);
  search_->setObjectName(u"rtSearch"_s);
  search_->setPlaceholderText(tr("Search"));
  search_->setFixedSize(380, 38);
  search_->setClearButtonEnabled(true);
  search_->addAction(QIcon(Theme::IconPath(u"search"_s)), QLineEdit::LeadingPosition);
  search_->setFont(Theme::Font(14));
  top_layout->addWidget(pane_button_);
  top_layout->addWidget(back_button_);
  top_layout->addWidget(forward_button_);
  top_layout->addSpacing(8);
  top_layout->addWidget(search_);
  top_layout->addStretch();

  QObject::connect(pane_button_, &QToolButton::toggled, this, &MainWindowShell::SetPaneVisible);
  QObject::connect(ui_->action_toggle_show_sidebar, &QAction::toggled, pane_button_, &QToolButton::setChecked);
  QObject::connect(back_button_, &QToolButton::clicked, this, [this]() { Navigate(-1); });
  QObject::connect(forward_button_, &QToolButton::clicked, this, [this]() { Navigate(1); });
  QObject::connect(search_, &QLineEdit::textChanged, this, &MainWindowShell::SearchTextChanged);

  // Player bar, built from MainWindow's actions and the existing track slider, sequence and analyzer.
  PlayerBar::Actions actions;
  actions.play_pause = ui_->action_play_pause;
  actions.previous = ui_->action_previous_track;
  actions.next = ui_->action_next_track;
  actions.stop = ui_->action_stop;
  actions.stop_after = ui_->action_stop_after_this_track;
  actions.love = ui_->action_love;
  actions.mute = ui_->action_mute;
  actions.equalizer = ui_->action_equalizer;
  actions.toggle_scrobbling = ui_->action_toggle_scrobbling;
  player_bar_ = new PlayerBar(app_, actions, ui_->track_slider, ui_->playlist_sequence, ui_->analyzer, window_);

  QObject::connect(&*app_->playlist_manager(), &PlaylistManager::CurrentSongChanged, player_bar_, &PlayerBar::SongChanged);
  QObject::connect(&*app_->current_albumcover_loader(), &CurrentAlbumCoverLoader::AlbumCoverLoaded, player_bar_, &PlayerBar::AlbumCoverLoaded);
  QObject::connect(player_bar_, &PlayerBar::ShowNowPlaying, this, [this]() { ShowView(views_.context, u"nowplaying"_s); });
  QObject::connect(player_bar_, &PlayerBar::ShowLyrics, this, [this]() { ShowView(views_.context, u"nowplaying"_s); });
  QObject::connect(player_bar_, &PlayerBar::ShowQueue, this, [this]() { ShowView(views_.queue, u"queue"_s); });
  QObject::connect(player_bar_, &PlayerBar::ShowOutputSettings, this, [this]() { if (callbacks_.open_output_settings) callbacks_.open_output_settings(); });

  // The classic player controls are hidden, they stay connected so nothing that uses them breaks.
  ui_->player_controls->hide();
  ui_->line_6->hide();

  // New layout: [sidebar | [top bar / splitter]] over the player bar.
  QWidget *central = ui_->centralWidget;
  QLayout *old_layout = central->layout();
  old_layout->removeWidget(ui_->splitter);
  delete old_layout;

  QVBoxLayout *root = new QVBoxLayout(central);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);
  QHBoxLayout *body = new QHBoxLayout;
  body->setContentsMargins(0, 0, 0, 0);
  body->setSpacing(0);
  QVBoxLayout *content = new QVBoxLayout;
  content->setContentsMargins(0, 0, 0, 0);
  content->setSpacing(0);
  content->addWidget(top_bar_);
  content->addWidget(ui_->splitter, 1);
  body->addWidget(sidebar_);
  body->addLayout(content, 1);
  root->addLayout(body, 1);
  root->addWidget(player_bar_);

  ui_->splitter->setHandleWidth(1);
  ui_->splitter->setChildrenCollapsible(false);

}

void MainWindowShell::SetUpPlaylistArea() {

  PlaylistContainer *container = ui_->playlist;
  container->setObjectName(u"rtPlaylistArea"_s);

  QWidget *toolbar = container->findChild<QWidget*>(u"toolbar"_s);
  QTabBar *tab_bar = container->findChild<QTabBar*>(u"tab_bar"_s);
  QHBoxLayout *toolbar_layout = toolbar ? qobject_cast<QHBoxLayout*>(toolbar->layout()) : nullptr;
  if (!toolbar || !toolbar_layout) return;

  toolbar->setObjectName(u"rtPlaylistToolbar"_s);
  toolbar_layout->setContentsMargins(20, 10, 20, 10);
  toolbar_layout->setSpacing(4);

  // Pane toggle first, as on the Home screen there's no top bar.
  QToolButton *pane_button = TopBarButton(toolbar, u"pane"_s, tr("Show or hide the side pane"));
  pane_button->setCheckable(true);
  pane_button->setChecked(ui_->action_toggle_show_sidebar->isChecked());
  QObject::connect(pane_button, &QToolButton::toggled, this, &MainWindowShell::SetPaneVisible);
  QObject::connect(ui_->action_toggle_show_sidebar, &QAction::toggled, pane_button, &QToolButton::setChecked);
  toolbar_layout->insertWidget(0, pane_button);
  toolbar_layout->insertSpacing(1, 8);

  // Playlist tabs as pills, in the toolbar row. They're always shown, Strawberry hides the bar when there's only one playlist.
  if (tab_bar) {
    if (QTimeLine *animation = container->findChild<QTimeLine*>()) QObject::disconnect(animation, nullptr, container, nullptr);
    tab_bar->setMaximumHeight(QWIDGETSIZE_MAX);
    tab_bar->setParent(toolbar);
    tab_bar->setExpanding(false);
    tab_bar->setDrawBase(false);
    toolbar_layout->insertWidget(2, tab_bar, 1);
  }

  // The toolbar buttons get the ryTunes icons.
  const QList<QPair<QString, QString>> buttons{{u"create_new"_s, u"add"_s}, {u"load"_s, u"open"_s}, {u"save"_s, u"save"_s}, {u"clear"_s, u"clear"_s}, {u"undo"_s, u"undo"_s}, {u"redo"_s, u"redo"_s}};
  for (const QPair<QString, QString> &button : buttons) {
    if (QToolButton *tool_button = toolbar->findChild<QToolButton*>(button.first)) {
      QIcon icon;
      icon.addFile(Theme::IconPath(button.second), QSize(20, 20), QIcon::Normal);
      icon.addFile(Theme::IconPath(button.second + u"-active"_s), QSize(20, 20), QIcon::Active);
      tool_button->setIcon(icon);
      tool_button->setIconSize(QSize(18, 18));
      tool_button->setFixedSize(34, 34);
    }
  }
  if (QWidget *line = toolbar->findChild<QWidget*>(u"line"_s)) line->hide();

  // Left-aligned header labels, like the rest of the table.
  container->view()->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);

  // Columns opens the playlist header's own show/hide menu, so the column state and its saving stay Strawberry's.
  QPushButton *columns = new QPushButton(QIcon(Theme::IconPath(u"columns"_s)), tr("Columns"), toolbar);
  columns->setObjectName(u"rtColumnsButton"_s);
  columns->setIconSize(QSize(16, 16));
  QObject::connect(columns, &QPushButton::clicked, this, [container, columns]() {
    QHeaderView *header = container->view()->header();
    const QPoint global_pos = columns->mapToGlobal(QPoint(0, columns->height() + 4));
    QContextMenuEvent event(QContextMenuEvent::Mouse, header->mapFromGlobal(global_pos), global_pos);
    QCoreApplication::sendEvent(header, &event);
  });
  const int search_index = toolbar_layout->indexOf(toolbar->findChild<QWidget*>(u"search_field"_s));
  toolbar_layout->insertWidget(search_index >= 0 ? search_index : toolbar_layout->count(), columns);
  if (QWidget *search_field = toolbar->findChild<QWidget*>(u"search_field"_s)) {
    search_field->setMaximumWidth(220);
    if (QLineEdit *edit = search_field->findChild<QLineEdit*>()) edit->setPlaceholderText(tr("Filter playlist"));
  }

}

void MainWindowShell::SetUpCollectionPane() {

  // "Group by Artist › Album" under the collection search.
  CollectionViewContainer *container = views_.collection;
  CollectionModel *model = app_->collection()->model();
  QVBoxLayout *layout = container ? qobject_cast<QVBoxLayout*>(container->layout()) : nullptr;
  if (!layout || !model) return;

  group_by_label_ = new QLabel(container);
  group_by_label_->setObjectName(u"rtGroupByLabel"_s);
  layout->insertWidget(layout->indexOf(container->filter_widget()) + 1, group_by_label_);
  QObject::connect(model, &CollectionModel::GroupingChanged, this, &MainWindowShell::UpdateGroupByLabel);
  UpdateGroupByLabel(model->GetGroupBy());

}

void MainWindowShell::UpdateGroupByLabel(const CollectionModel::Grouping g) {

  if (!group_by_label_) return;
  QStringList parts;
  for (const CollectionModel::GroupBy group_by : {g.first, g.second, g.third}) {
    if (group_by != CollectionModel::GroupBy::None) parts << SavedGroupingManager::GroupByToString(group_by);
  }
  group_by_label_->setText(parts.isEmpty() ? tr("No grouping") : tr("Group by %1").arg(parts.join(u" › "_s)));

}

void MainWindowShell::SetUpStatusLine() {

  // "55 tracks · 3:30:16" on the left is Strawberry's playlist summary, the modes go on the right.
  ui_->status_bar->setObjectName(u"rtStatusLine"_s);
  ui_->status_bar->setAttribute(Qt::WA_StyledBackground, true);
  ui_->status_bar_line->hide();
  ui_->playlist_sequence->hide();
  ui_->button_scrobble->hide();
  ui_->line_2->hide();
  ui_->line_5->hide();

  status_right_ = new QLabel(ui_->status_bar_internal);
  status_right_->setObjectName(u"rtStatusRight"_s);
  ui_->layout_status_bar_internal->addStretch();
  ui_->layout_status_bar_internal->addWidget(status_right_);
  ui_->layout_status_bar_internal->setContentsMargins(20, 0, 20, 0);
  ui_->status_bar->setFixedHeight(34);
  // The summary goes on the left.
  ui_->playlist_summary->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  ui_->playlist_summary->setMinimumWidth(0);

  QObject::connect(ui_->playlist_sequence, &PlaylistSequence::ShuffleModeChanged, this, &MainWindowShell::UpdateStatus);
  QObject::connect(ui_->playlist_sequence, &PlaylistSequence::RepeatModeChanged, this, &MainWindowShell::UpdateStatus);
  QObject::connect(&*app_->playlist_manager(), &PlaylistManager::CurrentChanged, this, &MainWindowShell::UpdateStatus);
  QObject::connect(&*app_->playlist_manager(), &PlaylistManager::PlaylistChanged, this, &MainWindowShell::UpdateStatus);
  UpdateStatus();

}

void MainWindowShell::UpdateStatus() {

  if (!status_right_) return;

  QString shuffle;
  switch (ui_->playlist_sequence->shuffle_mode()) {
    case PlaylistSequence::ShuffleMode::Off: shuffle = tr("Off"); break;
    case PlaylistSequence::ShuffleMode::All: shuffle = tr("All"); break;
    case PlaylistSequence::ShuffleMode::InsideAlbum: shuffle = tr("Inside album"); break;
    case PlaylistSequence::ShuffleMode::Albums: shuffle = tr("Albums"); break;
    case PlaylistSequence::ShuffleMode::Grouping: shuffle = tr("Grouping"); break;
  }
  QString repeat;
  switch (ui_->playlist_sequence->repeat_mode()) {
    case PlaylistSequence::RepeatMode::Off: repeat = tr("Off"); break;
    case PlaylistSequence::RepeatMode::Track: repeat = tr("Track"); break;
    case PlaylistSequence::RepeatMode::Album: repeat = tr("Album"); break;
    case PlaylistSequence::RepeatMode::Playlist: repeat = tr("Playlist"); break;
    case PlaylistSequence::RepeatMode::OneByOne: repeat = tr("One by one"); break;
    case PlaylistSequence::RepeatMode::Scan: repeat = tr("Scan"); break;
  }
  Playlist *playlist = app_->playlist_manager()->current();
  const bool dynamic = playlist && playlist->is_dynamic();

  status_right_->setText(tr("Dynamic mode: %1 · Shuffle: %2 · Repeat: %3").arg(dynamic ? tr("On") : tr("Off"), shuffle, repeat));

}

void MainWindowShell::ReloadSmartPlaylists() {

  if (!views_.smart_playlists || !sidebar_) return;

  QList<QPair<QString, QString>> items;
  const QAbstractItemModel *model = views_.smart_playlists->view()->model();
  // Smart playlists can be in a container item, list the leaves.
  std::function<void(const QModelIndex&)> walk = [&](const QModelIndex &parent) {
    for (int row = 0; row < model->rowCount(parent); ++row) {
      const QModelIndex idx = model->index(row, 0, parent);
      if (model->hasChildren(idx)) {
        walk(idx);
      }
      else {
        const QString name = idx.data(Qt::DisplayRole).toString();
        items << qMakePair(name, SmartPlaylistIcon(name));
      }
    }
  };
  walk(QModelIndex());
  sidebar_->SetSmartPlaylists(items);

}

void MainWindowShell::SetPaneVisible(const bool visible) {

  if (ui_->action_toggle_show_sidebar->isChecked() != visible) ui_->action_toggle_show_sidebar->setChecked(visible);
  ui_->sidebar_layout->setVisible(visible);

}

void MainWindowShell::ShowView(QWidget *view, const QString &key, const bool record_history) {

  if (!view) return;
  const int index = ui_->tabs->IndexOfTab(view);
  if (index < 0) return;

  navigating_ = true;
  ui_->tabs->SetCurrentIndex(index);
  navigating_ = false;
  SetPaneVisible(true);
  sidebar_->SetCurrent(key);
  // Home is the classic layout (screen 09), which has no top bar: its search is the collection filter.
  top_bar_->setVisible(key != "home"_L1);

  if (record_history && (history_.isEmpty() || history_.value(history_index_) != key)) {
    history_ = history_.mid(0, history_index_ + 1);
    history_ << key;
    history_index_ = static_cast<int>(history_.count()) - 1;
  }
  UpdateNavigationButtons();

}

void MainWindowShell::SetCollectionGrouping(const QString &key) {

  // Until the album, artist and track browse views exist, those items show the collection pane grouped to match.
  CollectionModel *model = app_->collection()->model();
  if (!model) return;

  static CollectionModel::Grouping home_grouping;
  static bool home_grouping_saved = false;
  if (!home_grouping_saved || sidebar_->current() == "home"_L1) {
    home_grouping = model->GetGroupBy();
    home_grouping_saved = true;
  }

  CollectionModel::Grouping grouping = home_grouping;
  if (key == "albums"_L1) {
    grouping = CollectionModel::Grouping(CollectionModel::GroupBy::Album, CollectionModel::GroupBy::None, CollectionModel::GroupBy::None);
  }
  else if (key == "artists"_L1) {
    grouping = CollectionModel::Grouping(CollectionModel::GroupBy::AlbumArtist, CollectionModel::GroupBy::Album, CollectionModel::GroupBy::None);
  }
  else if (key == "tracks"_L1) {
    grouping = CollectionModel::Grouping(CollectionModel::GroupBy::None, CollectionModel::GroupBy::None, CollectionModel::GroupBy::None);
  }
  if (model->GetGroupBy() != grouping) model->SetGroupBy(grouping);

}

void MainWindowShell::ItemActivated(const QString &key) {

  if (key == "home"_L1 || key == "albums"_L1 || key == "artists"_L1 || key == "tracks"_L1) {
    SetCollectionGrouping(key);
    ShowView(views_.collection, key);
  }
  else if (key == "youtubemusic"_L1) {
    ShowView(callbacks_.streaming_views().value(Song::Source::YouTubeMusic), key);
  }
  else if (key.startsWith("streaming:"_L1)) {
    ShowView(callbacks_.streaming_views().value(Song::SourceFromText(key.mid(10))), key);
  }
  else if (key == "radios"_L1) {
    ShowView(views_.radios, key);
  }
  else if (key == "playlists"_L1) {
    ShowView(views_.playlists, key);
  }
  else if (key == "files"_L1) {
    ShowView(views_.files, key);
  }
  else if (key == "devices"_L1) {
    ShowView(views_.devices, key);
  }
  else if (key == "nowplaying"_L1) {
    ShowView(views_.context, key);
  }
  else if (key == "queue"_L1) {
    ShowView(views_.queue, key);
  }
  else if (key.startsWith("smart:"_L1) && views_.smart_playlists) {
    // Opens the smart playlist in a new playlist tab, like "Open in new playlist" in the smart playlists pane.
    const int wanted = key.mid(6).toInt();
    const QAbstractItemModel *model = views_.smart_playlists->view()->model();
    int leaf = 0;
    QModelIndex found;
    std::function<void(const QModelIndex&)> walk = [&](const QModelIndex &parent) {
      for (int row = 0; row < model->rowCount(parent) && !found.isValid(); ++row) {
        const QModelIndex idx = model->index(row, 0, parent);
        if (model->hasChildren(idx)) walk(idx);
        else if (leaf++ == wanted) found = idx;
      }
    };
    walk(QModelIndex());
    if (found.isValid() && callbacks_.add_to_playlist) {
      QMimeData *q_mimedata = model->mimeData(QModelIndexList() << found);
      if (MimeData *mimedata = qobject_cast<MimeData*>(q_mimedata)) {
        mimedata->open_in_new_playlist_ = true;
      }
      callbacks_.add_to_playlist(q_mimedata);
    }
  }

}

void MainWindowShell::CurrentTabChanged(const int index) {

  Q_UNUSED(index)
  // Keeps the sidebar in step when something else changes the page, like "Show in collection".
  if (navigating_) return;
  QWidget *page = ui_->tabs->currentWidget();
  if (!page) return;
  const QList<QPair<QWidget*, QString>> views{{views_.collection, u"home"_s}, {views_.radios, u"radios"_s}, {views_.playlists, u"playlists"_s}, {views_.files, u"files"_s}, {views_.devices, u"devices"_s}, {views_.context, u"nowplaying"_s}, {views_.queue, u"queue"_s}};
  for (const QPair<QWidget*, QString> &view : views) {
    if (view.first && ui_->tabs->IndexOfTab(view.first) == ui_->tabs->currentIndex()) {
      if (view.second != "home"_L1 || (sidebar_->current() != "albums"_L1 && sidebar_->current() != "artists"_L1 && sidebar_->current() != "tracks"_L1)) {
        sidebar_->SetCurrent(view.second);
      }
      return;
    }
  }

}

void MainWindowShell::Navigate(const int offset) {

  const int index = history_index_ + offset;
  if (index < 0 || index >= history_.count()) return;
  history_index_ = index;
  const QString key = history_.value(index);
  // Re-run the item without adding to the history.
  const QStringList saved_history = history_;
  const int saved_index = history_index_;
  ItemActivated(key);
  history_ = saved_history;
  history_index_ = saved_index;
  UpdateNavigationButtons();

}

void MainWindowShell::UpdateNavigationButtons() {

  back_button_->setEnabled(history_index_ > 0);
  forward_button_->setEnabled(history_index_ >= 0 && history_index_ < history_.count() - 1);

}

void MainWindowShell::SearchTextChanged(const QString &text) {

  // The top bar search filters the collection, the same as the collection pane's search field.
  if (!views_.collection) return;
  if (QLineEdit *filter = views_.collection->filter_widget()->findChild<QLineEdit*>()) {
    if (filter->text() != text) filter->setText(text);
  }
  if (!text.isEmpty() && ui_->tabs->currentIndex() != ui_->tabs->IndexOfTab(views_.collection)) {
    ShowView(views_.collection, u"home"_s);
  }

}

}  // namespace RyTunes
