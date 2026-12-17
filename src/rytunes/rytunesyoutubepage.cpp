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

#include <QLabel>
#include <QPushButton>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QScrollBar>
#include <QHeaderView>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QPainter>
#include <QPainterPath>
#include <QMenu>
#include <QDir>
#include <QFrame>
#include <QStackedWidget>
#include <QDesktopServices>
#include <QGridLayout>

#include <functional>
#include <utility>

#include "core/application.h"
#include "utilities/timeutils.h"
#include "streaming/streamingservice.h"
#include "youtubemusic/youtubemusicservice.h"
#include "youtubemusic/youtubemusicdownloader.h"
#include "constants/youtubemusicsettings.h"

#include "rytunesyoutubepage.h"
#include "rytuneslibrary.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kRowHeight = 50;
constexpr int kThumbnailSize = 32;
constexpr int kPanelWidth = 300;
constexpr int kMaxPanelItems = 8;

QString VideoId(const Song &song) { return song.song_id(); }

QPixmap Rounded(const QPixmap &source, const int size, const qreal radius) {
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  QPainterPath path;
  path.addRoundedRect(QRectF(0, 0, size, size), radius, radius);
  painter.setClipPath(path);
  painter.drawPixmap(QRect(0, 0, size, size), source);
  return pixmap;
}

// Calls a function when the widget is clicked, for labels that act as links.
class ClickFilter : public QObject {
 public:
  ClickFilter(QWidget *widget, std::function<void()> on_click) : QObject(widget), on_click_(std::move(on_click)) {
    widget->installEventFilter(this);
    widget->setCursor(Qt::PointingHandCursor);
  }
  bool eventFilter(QObject *object, QEvent *event) override {
    if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) on_click_();
    return QObject::eventFilter(object, event);
  }
 private:
  std::function<void()> on_click_;
};

void DrawProgress(QPainter *painter, const QRect &rect, const int percent) {
  // A 70px accent bar plus the percentage.
  const QRect track(rect.left(), rect.center().y() - 1, 70, 3);
  painter->setPen(Qt::NoPen);
  painter->setBrush(Theme::Color::kTrackInactive);
  painter->drawRoundedRect(track, 1.5, 1.5);
  painter->setBrush(Theme::Color::kAccent);
  painter->drawRoundedRect(QRect(track.left(), track.top(), track.width() * percent / 100, track.height()), 1.5, 1.5);
  painter->setFont(Theme::Font(11, QFont::DemiBold));
  painter->setPen(Theme::Color::kAccent);
  painter->drawText(QRect(track.right() + 8, rect.top(), 40, rect.height()), Qt::AlignLeft | Qt::AlignVCenter, QString::number(percent) + u'%');
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// YouTubeResultsModel

YouTubeResultsModel::YouTubeResultsModel(QObject *parent) : QAbstractTableModel(parent) {}

void YouTubeResultsModel::SetSongs(const SongList &songs) {
  beginResetModel();
  songs_ = songs;
  endResetModel();
}

void YouTubeResultsModel::UpdateVideo(const QString &video_id) {
  for (int row = 0; row < songs_.count(); ++row) {
    if (VideoId(songs_[row]) == video_id) Q_EMIT dataChanged(index(row, 0), index(row, columnCount() - 1));
  }
}

int YouTubeResultsModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : static_cast<int>(songs_.count()); }

int YouTubeResultsModel::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : 4; }

QVariant YouTubeResultsModel::data(const QModelIndex &idx, const int role) const {

  if (!idx.isValid() || role != Qt::DisplayRole) return QVariant();
  const Song &song = songs_[idx.row()];
  switch (static_cast<Column>(idx.column())) {
    case Column::Song: return song.title();
    case Column::Album: return song.album();
    case Column::Time: return song.length_nanosec() > 0 ? Utilities::PrettyTimeNanosec(song.length_nanosec()) : QString();
    case Column::Status: return QString();
  }
  return QVariant();

}

QVariant YouTubeResultsModel::headerData(const int section, const Qt::Orientation orientation, const int role) const {
  if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
  switch (static_cast<Column>(section)) {
    case Column::Song: return tr("Song").toUpper();
    case Column::Album: return tr("Album").toUpper();
    case Column::Time: return tr("Time").toUpper();
    case Column::Status: return QString();
  }
  return QVariant();
}

// ---------------------------------------------------------------------------------------------------------------------
// YouTubeResultsView

YouTubeResultsView::YouTubeResultsView(YouTubePage *page, QWidget *parent)
    : QTreeView(parent),
      page_(page),
      model_(new YouTubeResultsModel(this)) {

  setObjectName(u"rtTrackTable"_s);
  setModel(model_);
  setItemDelegate(new YouTubeResultsDelegate(this));
  setRootIsDecorated(false);
  setUniformRowHeights(true);
  setAllColumnsShowFocus(true);
  setSelectionMode(QAbstractItemView::ExtendedSelection);
  setSelectionBehavior(QAbstractItemView::SelectRows);
  setEditTriggers(QAbstractItemView::NoEditTriggers);
  setMouseTracking(true);
  setFrameShape(QFrame::NoFrame);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  header()->setObjectName(u"rtTrackTableHeader"_s);
  header()->setStretchLastSection(false);
  header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  header()->setFixedHeight(32);
  QObject::connect(this, &QTreeView::doubleClicked, this, [this](const QModelIndex &idx) { page_->Play(model_->songs(), idx.row()); });

}

QRect YouTubeResultsView::StatusButtonRect(const QRect &cell) {
  return QRect(cell.right() - 96, cell.center().y() - 14, 90, 28);
}

void YouTubeResultsView::resizeEvent(QResizeEvent *e) {
  QTreeView::resizeEvent(e);
  const int width = viewport()->width();
  const int fixed = 64 + 130;
  const bool album_hidden = isColumnHidden(static_cast<int>(YouTubeResultsModel::Column::Album));
  header()->resizeSection(0, album_hidden ? width - fixed : (width - fixed) * 55 / 100);
  header()->resizeSection(1, (width - fixed) * 45 / 100);
  header()->resizeSection(2, 64);
  header()->resizeSection(3, 130);
}

void YouTubeResultsView::mouseMoveEvent(QMouseEvent *e) {
  const QModelIndex idx = indexAt(e->pos());
  // Links: the album column and the artist line.
  bool link = false;
  if (idx.isValid()) {
    const Song song = model_->songs().value(idx.row());
    link = (idx.column() == static_cast<int>(YouTubeResultsModel::Column::Album) && !song.album_id().isEmpty() && !header()->isHidden()) || (idx.column() == static_cast<int>(YouTubeResultsModel::Column::Song) && !song.artist_id().isEmpty() && e->pos().y() > visualRect(idx).center().y() + 2);
  }
  viewport()->setCursor(link ? Qt::PointingHandCursor : Qt::ArrowCursor);
  if (idx.row() != hover_.row()) {
    hover_ = idx;
    viewport()->update();
  }
  QTreeView::mouseMoveEvent(e);
}

void YouTubeResultsView::leaveEvent(QEvent *e) {
  hover_ = QModelIndex();
  viewport()->update();
  QTreeView::leaveEvent(e);
}

void YouTubeResultsView::mouseReleaseEvent(QMouseEvent *e) {

  // The Download button in the status column.
  const QModelIndex idx = indexAt(e->pos());
  // The album name opens the album, the artist line under the title opens the artist.
  if (e->button() == Qt::LeftButton && idx.isValid() && !(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
    const Song song = model_->songs().value(idx.row());
    const QRect cell = visualRect(idx);
    if (idx.column() == static_cast<int>(YouTubeResultsModel::Column::Album) && !song.album_id().isEmpty() && !header()->isHidden()) {
      page_->OpenAlbumOf(song);
      e->accept();
      return;
    }
    if (idx.column() == static_cast<int>(YouTubeResultsModel::Column::Song) && !song.artist_id().isEmpty() && e->pos().y() > cell.center().y() + 2) {
      page_->OpenArtistOf(song);
      e->accept();
      return;
    }
  }
  if (e->button() == Qt::LeftButton && idx.isValid() && idx.column() == static_cast<int>(YouTubeResultsModel::Column::Status)) {
    const Song song = model_->songs().value(idx.row());
    const DownloadState state = page_->State(song);
    if ((state.status == DownloadState::Status::None || state.status == DownloadState::Status::Failed) && StatusButtonRect(visualRect(idx)).contains(e->pos())) {
      page_->Download(SongList() << song);
      e->accept();
      return;
    }
  }
  QTreeView::mouseReleaseEvent(e);

}

void YouTubeResultsView::contextMenuEvent(QContextMenuEvent *e) {

  const QModelIndex idx = indexAt(e->pos());
  if (idx.isValid() && !selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
    selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  }
  QModelIndexList rows = selectionModel()->selectedRows();
  std::sort(rows.begin(), rows.end());
  SongList songs;
  for (const QModelIndex &row : std::as_const(rows)) songs << model_->songs().value(row.row());
  if (songs.isEmpty()) return;

  QMenu *menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->addAction(tr("Play"), menu, [this, songs]() { page_->Play(songs, 0); });
  menu->addAction(tr("Download to collection"), menu, [this, songs]() { page_->Download(songs); });
  // The album and artist pages, here or on the YouTube Music website.
  const Song first = songs.first();
  if (!first.album_id().isEmpty() || !first.artist_id().isEmpty()) menu->addSeparator();
  if (!first.album_id().isEmpty()) {
    menu->addAction(tr("Go to album “%1”").arg(QString(first.album()).replace(u'&', u"&&"_s)), menu, [this, first]() { page_->OpenAlbumOf(first); });
  }
  if (!first.artist_id().isEmpty()) {
    menu->addAction(tr("Go to artist “%1”").arg(QString(first.artist().section(u", "_s, 0, 0)).replace(u'&', u"&&"_s)), menu, [this, first]() { page_->OpenArtistOf(first); });
  }
  menu->addSeparator();
  const QString video_id = first.song_id();
  menu->addAction(tr("Open on music.youtube.com"), menu, [video_id]() { QDesktopServices::openUrl(QUrl(u"https://music.youtube.com/watch?v="_s + video_id)); });
  if (!first.album_id().isEmpty()) {
    const QString album_id = first.album_id();
    menu->addAction(tr("Open the album on music.youtube.com"), menu, [album_id]() { QDesktopServices::openUrl(QUrl(u"https://music.youtube.com/browse/"_s + album_id)); });
  }
  if (!first.artist_id().isEmpty()) {
    const QString artist_id = first.artist_id();
    menu->addAction(tr("Open the artist on music.youtube.com"), menu, [artist_id]() { QDesktopServices::openUrl(QUrl(u"https://music.youtube.com/channel/"_s + artist_id)); });
  }
  menu->popup(e->globalPos());

}

// ---------------------------------------------------------------------------------------------------------------------
// YouTubeResultsDelegate

YouTubeResultsDelegate::YouTubeResultsDelegate(YouTubeResultsView *view) : QStyledItemDelegate(view), view_(view) {}

QSize YouTubeResultsDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const {
  Q_UNUSED(idx)
  return QSize(option.rect.width(), kRowHeight);
}

void YouTubeResultsDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const {

  const Song &song = view_->results_model()->songs()[idx.row()];
  const YouTubeResultsModel::Column column = static_cast<YouTubeResultsModel::Column>(idx.column());
  const bool selected = option.state & QStyle::State_Selected;
  const bool hover = idx.row() == view_->hover_index().row();

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  if (selected || hover) painter->fillRect(option.rect, selected ? Theme::Color::kControl : Theme::Color::kPanel);
  painter->setPen(Theme::Color::kBorderSubtle);
  painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());

  const QRect rect = option.rect.adjusted(8, 0, -8, 0);
  switch (column) {
    case YouTubeResultsModel::Column::Song:{
      const QRect thumbnail(rect.left(), rect.center().y() - kThumbnailSize / 2, kThumbnailSize, kThumbnailSize);
      if (Library *library = view_->page()->library()) painter->drawPixmap(thumbnail, Rounded(library->SongCover(song, kThumbnailSize * 2), kThumbnailSize, 3));
      const QRect text(thumbnail.right() + 12, rect.top() + 7, rect.width() - kThumbnailSize - 12, 18);
      QFont title_font = Theme::Font(13, QFont::DemiBold);
      painter->setFont(title_font);
      painter->setPen(Theme::Color::kTextPrimary);
      painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(title_font).elidedText(song.title(), Qt::ElideRight, text.width()));
      painter->setFont(Theme::Font(11));
      painter->setPen(Theme::Color::kTextSecondary);
      painter->drawText(text.translated(0, 17), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(Theme::Font(11)).elidedText(song.artist(), Qt::ElideRight, text.width()));
      break;
    }
    case YouTubeResultsModel::Column::Album:{
      const QFont font = Theme::Font(13);
      painter->setFont(font);
      painter->setPen(Theme::Color::kTextSecondary);
      painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(font).elidedText(song.album(), Qt::ElideRight, rect.width()));
      break;
    }
    case YouTubeResultsModel::Column::Time:
      painter->setFont(Theme::Font(13));
      painter->setPen(Theme::Color::kTextSecondary);
      painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, idx.data().toString());
      break;
    case YouTubeResultsModel::Column::Status:{
      const DownloadState state = view_->page()->State(song);
      switch (state.status) {
        case DownloadState::Status::Added:{
          painter->setFont(Theme::Font(11, QFont::DemiBold));
          painter->setPen(Theme::Color::kTextPrimary);
          painter->drawText(rect, Qt::AlignRight | Qt::AlignVCenter, u"✓  "_s + tr("In library"));
          break;
        }
        case DownloadState::Status::Queued:
          painter->setFont(Theme::Font(11));
          painter->setPen(Theme::Color::kTextSecondary);
          painter->drawText(rect, Qt::AlignRight | Qt::AlignVCenter, tr("Queued"));
          break;
        case DownloadState::Status::Downloading:
          DrawProgress(painter, QRect(rect.right() - 118, rect.top(), 118, rect.height()), state.percent);
          break;
        case DownloadState::Status::None:
        case DownloadState::Status::Failed:{
          // The outlined Download pill.
          const QRect button = YouTubeResultsView::StatusButtonRect(option.rect);
          painter->setPen(QPen(state.status == DownloadState::Status::Failed ? Theme::Color::kAccent : Theme::Color::kBorderStrong, 1));
          painter->setBrush(Qt::NoBrush);
          painter->drawRoundedRect(QRectF(button).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
          painter->drawPixmap(QRect(button.left() + 12, button.center().y() - 6, 12, 12), QIcon(Theme::IconPath(u"download-active"_s)).pixmap(12, 12));
          painter->setFont(Theme::Font(11, QFont::DemiBold));
          painter->setPen(Theme::Color::kTextPrimary);
          painter->drawText(button.adjusted(28, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter, state.status == DownloadState::Status::Failed ? tr("Retry") : tr("Download"));
          break;
        }
      }
      break;
    }
  }
  painter->restore();

}

// ---------------------------------------------------------------------------------------------------------------------
// YouTubePage

YouTubePage::YouTubePage(BrowseHost *host, SharedPtr<YouTubeMusicService> service, std::function<void()> open_settings, QWidget *parent)
    : BrowsePage(host, parent),
      service_(service),
      open_settings_(open_settings),
      tab_(Tab::Songs),
      hide_downloads_(false),
      search_id_(0),
      views_(nullptr),
      search_view_(nullptr),
      album_request_id_(-1),
      artist_request_id_(-1) {

  QHBoxLayout *layout = new QHBoxLayout(this);
  layout->setContentsMargins(44, 4, 28, 16);
  layout->setSpacing(24);

  // Left: the search results (header, tabs, album cards and songs), an album, or an artist.
  views_ = new QStackedWidget(this);
  search_view_ = new QWidget(views_);
  QVBoxLayout *left = new QVBoxLayout(search_view_);
  left->setContentsMargins(0, 0, 0, 0);
  left->setSpacing(0);
  left->addWidget(Kit::Overline(tr("YouTube Music"), this));
  left->addSpacing(4);
  title_ = Kit::Label(tr("Search YouTube Music"), 36, QFont::ExtraBold, u"rtPageTitle"_s, this);
  left->addWidget(title_);
  status_ = Kit::Label(tr("Type in the search field above to find songs, albums and artists."), 13, QFont::Normal, u"rtSecondary"_s, this);
  left->addWidget(status_);
  left->addSpacing(14);
  QHBoxLayout *tabs = new QHBoxLayout;
  tabs->setSpacing(8);
  QButtonGroup *tab_group = new QButtonGroup(this);
  const QList<QPair<QString, Tab>> tab_list{{tr("Songs"), Tab::Songs}, {tr("Albums"), Tab::Albums}, {tr("Artists"), Tab::Artists}};
  for (const QPair<QString, Tab> &t : tab_list) {
    QPushButton *pill = Kit::Pill(t.first, this);
    pill->setObjectName(u"rtFilterPill"_s);
    pill->setCheckable(true);
    pill->setChecked(t.second == tab_);
    tab_group->addButton(pill);
    const Tab value = t.second;
    QObject::connect(pill, &QPushButton::clicked, this, [this, value]() {
      tab_ = value;
      if (!query_.isEmpty()) StartSearch();
    });
    tabs->addWidget(pill);
  }
  tabs->addStretch();
  QPushButton *hide = Kit::Pill(tr("Hide downloads"), this);
  hide->setObjectName(u"rtFilterPill"_s);
  hide->setCheckable(true);
  hide->setToolTip(tr("Hide the songs that are already in your collection"));
  QObject::connect(hide, &QPushButton::toggled, this, [this](const bool on) { hide_downloads_ = on; ShowResults(); });
  tabs->addWidget(hide);
  left->addLayout(tabs);
  left->addSpacing(16);

  // Songs: album cards over the song table. Albums and Artists: album sections.
  results_holder_ = new QWidget(this);
  QVBoxLayout *holder_layout = new QVBoxLayout(results_holder_);
  holder_layout->setContentsMargins(0, 0, 0, 0);
  holder_layout->setSpacing(14);
  cards_ = new QWidget(results_holder_);
  cards_layout_ = new QHBoxLayout(cards_);
  cards_layout_->setContentsMargins(0, 0, 0, 0);
  cards_layout_->setSpacing(12);
  holder_layout->addWidget(cards_);
  results_view_ = new YouTubeResultsView(this, results_holder_);
  holder_layout->addWidget(results_view_, 1);
  sections_ = new QWidget;
  sections_->setObjectName(u"rtBrowsePage"_s);
  sections_layout_ = new QVBoxLayout(sections_);
  sections_layout_->setContentsMargins(0, 0, 12, 0);
  sections_layout_->setSpacing(0);
  sections_layout_->addStretch();
  QScrollArea *sections_area = new QScrollArea(results_holder_);
  sections_area->setObjectName(u"rtPageScroll"_s);
  sections_area->setWidgetResizable(true);
  sections_area->setFrameShape(QFrame::NoFrame);
  sections_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  sections_area->setWidget(sections_);
  sections_area->setProperty("sections", true);
  holder_layout->addWidget(sections_area, 1);
  left->addWidget(results_holder_, 1);
  views_->addWidget(search_view_);
  views_->addWidget(BuildAlbumView());
  views_->addWidget(BuildArtistView());
  layout->addWidget(views_, 1);

  // Right: the downloads panel.
  QFrame *panel = new QFrame(this);
  panel->setObjectName(u"rtDownloadsPanel"_s);
  panel->setFixedWidth(kPanelWidth);
  QVBoxLayout *panel_layout = new QVBoxLayout(panel);
  panel_layout->setContentsMargins(16, 16, 16, 16);
  panel_layout->setSpacing(10);
  QHBoxLayout *panel_header = new QHBoxLayout;
  panel_header->addWidget(Kit::Label(tr("Downloads"), 15, QFont::Bold, u"rtSectionTitle"_s, panel));
  panel_header->addStretch();
  downloads_counts_ = Kit::Label(QString(), 11, QFont::Normal, u"rtTertiary"_s, panel);
  panel_header->addWidget(downloads_counts_);
  panel_layout->addLayout(panel_header);
  downloads_layout_ = new QVBoxLayout;
  downloads_layout_->setSpacing(10);
  panel_layout->addLayout(downloads_layout_);
  download_error_ = Kit::Label(QString(), 11, QFont::Normal, u"rtErrorText"_s, panel);
  download_error_->setWordWrap(true);
  download_error_->hide();
  panel_layout->addWidget(download_error_);
  QFrame *line = new QFrame(panel);
  line->setObjectName(u"rtSeparator"_s);
  line->setFixedHeight(1);
  panel_layout->addSpacing(4);
  panel_layout->addWidget(line);
  panel_layout->addSpacing(4);
  panel_layout->addWidget(Kit::Overline(tr("Save settings"), panel));
  QGridLayout *grid = new QGridLayout;
  grid->setHorizontalSpacing(12);
  grid->setVerticalSpacing(8);
  setting_format_ = Kit::Label(QString(), 12, QFont::DemiBold, u"rtSectionTitle"_s, panel);
  setting_directory_ = Kit::Label(QString(), 12, QFont::DemiBold, u"rtSectionTitle"_s, panel);
  const QList<QPair<QString, QLabel*>> rows{
    {tr("Format"), setting_format_},
    {tr("Save to"), setting_directory_},
    {tr("Tags"), Kit::Label(tr("From YouTube metadata"), 12, QFont::DemiBold, u"rtSectionTitle"_s, panel)},
    {tr("Add to collection"), Kit::Label(tr("On"), 12, QFont::DemiBold, u"rtSectionTitle"_s, panel)},
  };
  for (int i = 0; i < rows.count(); ++i) {
    grid->addWidget(Kit::Label(rows[i].first, 12, QFont::Normal, u"rtSecondary"_s, panel), i, 0);
    rows[i].second->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grid->addWidget(rows[i].second, i, 1);
  }
  grid->setColumnStretch(1, 1);
  panel_layout->addLayout(grid);
  panel_layout->addSpacing(6);
  QPushButton *settings = Kit::Pill(tr("Download settings"), panel);
  QObject::connect(settings, &QPushButton::clicked, this, [this]() { if (open_settings_) open_settings_(); });
  panel_layout->addWidget(settings);
  QPushButton *cancel_all = Kit::Pill(tr("Cancel all downloads"), panel);
  QObject::connect(cancel_all, &QPushButton::clicked, this, [this]() { if (service_ && service_->downloader()) service_->downloader()->CancelAll(); });
  panel_layout->addWidget(cancel_all);
  panel_layout->addStretch();
  QVBoxLayout *right = new QVBoxLayout;
  right->setContentsMargins(0, 0, 0, 0);
  right->addWidget(panel);
  right->addStretch();
  layout->addLayout(right);

  search_timer_.setSingleShot(true);
  search_timer_.setInterval(450);
  QObject::connect(&search_timer_, &QTimer::timeout, this, &YouTubePage::StartSearch);
  if (service_) {
    QObject::connect(&*service_, &StreamingService::SearchResults, this, &YouTubePage::SearchResults);
    QObject::connect(&*service_, &StreamingService::SearchUpdateStatus, this, &YouTubePage::SearchStatus);
    QObject::connect(&*service_, &YouTubeMusicService::DownloadError, this, &YouTubePage::DownloadError);
    QObject::connect(&*service_, &YouTubeMusicService::AlbumBrowsed, this, &YouTubePage::AlbumBrowsed);
    QObject::connect(&*service_, &YouTubeMusicService::ArtistBrowsed, this, &YouTubePage::ArtistBrowsed);
    if (YouTubeMusicDownloader *downloader = service_->downloader()) {
      QObject::connect(downloader, &YouTubeMusicDownloader::SongQueued, this, &YouTubePage::JobQueued);
      QObject::connect(downloader, &YouTubeMusicDownloader::SongProgress, this, &YouTubePage::JobProgress);
      QObject::connect(downloader, &YouTubeMusicDownloader::SongFinished, this, &YouTubePage::JobFinished);
    }
  }
  QObject::connect(library_, &Library::Changed, this, [this]() { results_view_->viewport()->update(); UpdateDownloadsPanel(); });
  QObject::connect(library_, &Library::CoverLoaded, results_view_->viewport(), qOverload<>(&QWidget::update));
  QObject::connect(library_, &Library::CoverLoaded, this, [this](const QString &key) {
    for (const Song &song : std::as_const(download_list_)) {
      if (Library::SongCoverKey(song) == key) {
        UpdateDownloadsPanel();
        return;
      }
    }
  });

  ShowResults();
  UpdateDownloadsPanel();
  UpdateSaveSettings();

}

void YouTubePage::SetFilter(const QString &text) {
  query_ = text.trimmed();
  if (query_.isEmpty()) {
    search_timer_.stop();
    results_.clear();
    ShowResults();
    return;
  }
  search_timer_.start();
}

void YouTubePage::StartSearch() {

  if (!service_ || query_.isEmpty()) return;
  title_->setText(tr("Results for “%1”").arg(query_));
  status_->setText(tr("Searching…"));
  StreamingService::SearchType type = StreamingService::SearchType::Songs;
  if (tab_ == Tab::Albums) type = StreamingService::SearchType::Albums;
  if (tab_ == Tab::Artists) type = StreamingService::SearchType::Artists;
  search_id_ = service_->Search(query_, type);
  UpdateSaveSettings();

}

void YouTubePage::SearchStatus(const int id, const QString &text) {
  if (id == search_id_) status_->setText(text);
}

void YouTubePage::SearchResults(const int id, const SongMap &songs, const QString &error) {

  if (id != search_id_) return;
  results_ = songs.values();
  status_->setText(error.isEmpty() ? (results_.count() == 1 ? tr("1 song") : tr("%1 songs").arg(results_.count())) : error);
  ShowResults();

}

SongList YouTubePage::VisibleSongs() const {
  if (!hide_downloads_) return results_;
  SongList songs;
  for (const Song &song : results_) {
    if (State(song).status != DownloadState::Status::Added) songs << song;
  }
  return songs;
}

QList<SongList> YouTubePage::GroupByAlbum(const SongList &songs) const {

  QList<SongList> albums;
  QHash<QString, int> index;
  for (const Song &song : songs) {
    const QString key = song.album_id().isEmpty() ? song.album() + u'\x1f' + song.artist() : song.album_id();
    if (song.album().isEmpty()) continue;
    auto it = index.find(key);
    if (it == index.end()) {
      it = index.insert(key, static_cast<int>(albums.count()));
      albums << SongList();
    }
    albums[it.value()] << song;
  }
  for (SongList &album : albums) {
    std::stable_sort(album.begin(), album.end(), [](const Song &a, const Song &b) { return a.track() < b.track(); });
  }
  return albums;

}

void YouTubePage::ShowResults() {

  const SongList songs = VisibleSongs();
  QScrollArea *sections_area = results_holder_->findChild<QScrollArea*>();
  const bool songs_tab = tab_ == Tab::Songs;
  cards_->setVisible(songs_tab && !songs.isEmpty());
  results_view_->setVisible(songs_tab);
  sections_area->setVisible(!songs_tab);

  // Clear the cards and sections.
  while (QLayoutItem *item = cards_layout_->takeAt(0)) {
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }
  while (sections_layout_->count() > 1) {
    QLayoutItem *item = sections_layout_->takeAt(0);
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }

  if (results_.isEmpty() && query_.isEmpty()) {
    title_->setText(tr("Search YouTube Music"));
    status_->setText(tr("Type in the search field above to find songs, albums and artists."));
  }

  const QList<SongList> albums = GroupByAlbum(songs);
  if (songs_tab) {
    results_view_->results_model()->SetSongs(songs);
    // The two albums with the most results.
    QList<SongList> top = albums;
    std::stable_sort(top.begin(), top.end(), [](const SongList &a, const SongList &b) { return a.count() > b.count(); });
    for (int i = 0; i < qMin(2, static_cast<int>(top.count())); ++i) cards_layout_->addWidget(AlbumCard(top[i], cards_), 1);
    if (top.count() == 1) cards_layout_->addStretch(1);
  }
  else {
    for (int i = 0; i < albums.count(); ++i) {
      if (i > 0) {
        QFrame *line = new QFrame;
        line->setObjectName(u"rtSeparator"_s);
        line->setFixedHeight(1);
        sections_layout_->insertWidget(sections_layout_->count() - 1, line);
      }
      sections_layout_->insertWidget(sections_layout_->count() - 1, AlbumSectionWidget(albums[i], sections_));
    }
  }

}

QWidget *YouTubePage::AlbumCard(const SongList &songs, QWidget *parent) {

  // Cover, title, "Album · year · N songs", and "x of y in library" or Download album.
  const Song &first = songs.first();
  QFrame *card = new QFrame(parent);
  card->setObjectName(u"rtResultCard"_s);
  QHBoxLayout *layout = new QHBoxLayout(card);
  layout->setContentsMargins(10, 10, 14, 10);
  layout->setSpacing(14);
  QLabel *cover = new QLabel(card);
  cover->setFixedSize(64, 64);
  cover->setPixmap(Rounded(library_->SongCover(first, 128), 64, 3));
  const QString cover_key = Library::SongCoverKey(first);
  QObject::connect(library_, &Library::CoverLoaded, cover, [this, cover, first, cover_key](const QString &key) {
    if (key == cover_key) cover->setPixmap(Rounded(library_->SongCover(first, 128), 64, 3));
  });
  layout->addWidget(cover);
  QVBoxLayout *text = new QVBoxLayout;
  text->setSpacing(2);
  text->addStretch();
  QLabel *title = Kit::Label(first.album(), 14, QFont::Bold, u"rtSectionTitle"_s, card);
  title->setMinimumWidth(80);
  if (!first.album_id().isEmpty()) {
    new ClickFilter(cover, [this, first]() { OpenAlbumOf(first); });
    new ClickFilter(title, [this, first]() { OpenAlbumOf(first); });
  }
  text->addWidget(title);
  QStringList meta{tr("Album")};
  if (first.year() > 0) meta << QString::number(first.year());
  meta << (songs.count() == 1 ? tr("1 song") : tr("%1 songs").arg(songs.count()));
  text->addWidget(Kit::Label(meta.join(u" · "_s), 11, QFont::Normal, u"rtSecondary"_s, card));
  text->addStretch();
  layout->addLayout(text, 1);

  int in_library = 0;
  for (const Song &song : songs) in_library += State(song).status == DownloadState::Status::Added ? 1 : 0;
  if (in_library > 0) {
    layout->addWidget(Kit::Label(tr("%1 of %2 in library").arg(in_library).arg(songs.count()), 11, QFont::Normal, u"rtSecondary"_s, card));
  }
  if (in_library < songs.count()) {
    QPushButton *download = Kit::Pill(tr("Download album"), card, u"download"_s, true);
    QObject::connect(download, &QPushButton::clicked, this, [this, songs]() { Download(songs); });
    layout->addWidget(download);
  }
  return card;

}

QWidget *YouTubePage::AlbumSectionWidget(const SongList &songs, QWidget *parent) {

  const Song &first = songs.first();
  QWidget *section = new QWidget(parent);
  QHBoxLayout *layout = new QHBoxLayout(section);
  layout->setContentsMargins(0, 18, 0, 18);
  layout->setSpacing(24);
  QLabel *cover = new QLabel(section);
  cover->setFixedSize(150, 150);
  cover->setPixmap(Rounded(library_->SongCover(first, 300), 150, 4));
  const QString cover_key = Library::SongCoverKey(first);
  QObject::connect(library_, &Library::CoverLoaded, cover, [this, cover, first, cover_key](const QString &key) {
    if (key == cover_key) cover->setPixmap(Rounded(library_->SongCover(first, 300), 150, 4));
  });
  QVBoxLayout *left = new QVBoxLayout;
  left->addWidget(cover);
  left->addStretch();
  layout->addLayout(left);

  QVBoxLayout *right = new QVBoxLayout;
  right->setSpacing(4);
  QHBoxLayout *header = new QHBoxLayout;
  QVBoxLayout *titles = new QVBoxLayout;
  titles->setSpacing(2);
  QLabel *section_title = Kit::Label(first.album(), 20, QFont::Bold, u"rtSectionTitle"_s, section);
  titles->addWidget(section_title);
  if (!first.album_id().isEmpty()) {
    new ClickFilter(section_title, [this, first]() { OpenAlbumOf(first); });
    new ClickFilter(cover, [this, first]() { OpenAlbumOf(first); });
  }
  QStringList meta{first.artist()};
  if (first.year() > 0) meta << QString::number(first.year());
  meta << (songs.count() == 1 ? tr("1 song") : tr("%1 songs").arg(songs.count()));
  QLabel *section_meta = Kit::Label(meta.join(u" · "_s), 12, QFont::Normal, u"rtSecondary"_s, section);
  titles->addWidget(section_meta);
  if (!first.artist_id().isEmpty()) new ClickFilter(section_meta, [this, first]() { OpenArtistOf(first); });
  header->addLayout(titles, 1);
  QPushButton *play = Kit::Pill(tr("Play"), section, u"play"_s);
  QObject::connect(play, &QPushButton::clicked, this, [this, songs]() { Play(songs, 0); });
  QPushButton *download = Kit::Pill(tr("Download album"), section, u"download"_s, true);
  QObject::connect(download, &QPushButton::clicked, this, [this, songs]() { Download(songs); });
  header->addWidget(play, 0, Qt::AlignTop);
  header->addWidget(download, 0, Qt::AlignTop);
  right->addLayout(header);
  right->addSpacing(8);
  YouTubeResultsView *view = new YouTubeResultsView(this, section);
  view->header()->hide();
  view->results_model()->SetSongs(songs);
  view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  view->setFixedHeight(static_cast<int>(songs.count()) * kRowHeight + 2);
  QObject::connect(library_, &Library::CoverLoaded, view->viewport(), qOverload<>(&QWidget::update));
  right->addWidget(view);
  layout->addLayout(right, 1);
  return section;

}

DownloadState YouTubePage::State(const Song &song) const {

  const QString video_id = VideoId(song);
  const auto it = states_.constFind(video_id);
  if (it != states_.constEnd() && it->status != DownloadState::Status::None) {
    // A failed song that's in the collection after all counts as added.
    if (it->status != DownloadState::Status::Failed || !library_->HasYouTubeVideo(video_id)) return it.value();
  }
  DownloadState state;
  if (library_->HasYouTubeVideo(video_id)) state.status = DownloadState::Status::Added;
  return state;

}

void YouTubePage::Download(const SongList &songs) {

  SongList to_download;
  for (const Song &song : songs) {
    const DownloadState::Status status = State(song).status;
    if (status == DownloadState::Status::None || status == DownloadState::Status::Failed) to_download << song;
  }
  if (to_download.isEmpty() || !service_) return;
  download_error_->hide();
  service_->DownloadSongs(to_download);

}

void YouTubePage::Play(const SongList &songs, const int row) {
  host_->PlaySongs(songs, row, false);
}

void YouTubePage::JobQueued(const Song &song) {

  const QString video_id = VideoId(song);
  DownloadState &state = states_[video_id];
  state.status = DownloadState::Status::Queued;
  state.percent = 0;
  for (int i = 0; i < download_list_.count(); ++i) {
    if (VideoId(download_list_[i]) == video_id) {
      download_list_.removeAt(i);
      break;
    }
  }
  download_list_.prepend(song);
  results_view_->results_model()->UpdateVideo(video_id);
  UpdateDownloadsPanel();

}

void YouTubePage::JobProgress(const QString &video_id, const int percent) {

  DownloadState &state = states_[video_id];
  state.status = DownloadState::Status::Downloading;
  state.percent = percent;
  results_view_->results_model()->UpdateVideo(video_id);
  for (YouTubeResultsView *view : findChildren<YouTubeResultsView*>()) view->viewport()->update();
  UpdateDownloadsPanel();

}

void YouTubePage::JobFinished(const QString &video_id, const bool success) {

  DownloadState &state = states_[video_id];
  state.status = success ? DownloadState::Status::Added : DownloadState::Status::Failed;
  state.percent = success ? 100 : 0;
  results_view_->results_model()->UpdateVideo(video_id);
  for (YouTubeResultsView *view : findChildren<YouTubeResultsView*>()) view->viewport()->update();
  UpdateDownloadsPanel();

}

void YouTubePage::DownloadError(const QString &error) {
  download_error_->setText(error);
  download_error_->show();
}

void YouTubePage::UpdateDownloadsPanel() {

  while (QLayoutItem *item = downloads_layout_->takeAt(0)) {
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }

  int active = 0;
  int queued = 0;
  for (const Song &song : std::as_const(download_list_)) {
    const DownloadState::Status status = State(song).status;
    if (status == DownloadState::Status::Downloading) ++active;
    if (status == DownloadState::Status::Queued) ++queued;
  }
  downloads_counts_->setText(tr("%1 active · %2 queued").arg(active).arg(queued));

  if (download_list_.isEmpty()) {
    QLabel *empty = Kit::Label(tr("Songs you download appear here and in your collection."), 12, QFont::Normal, u"rtSecondary"_s, this);
    empty->setWordWrap(true);
    downloads_layout_->addWidget(empty);
    return;
  }

  for (int i = 0; i < qMin(kMaxPanelItems, static_cast<int>(download_list_.count())); ++i) {
    const Song &song = download_list_[i];
    const DownloadState state = State(song);
    QWidget *row = new QWidget(this);
    QHBoxLayout *row_layout = new QHBoxLayout(row);
    row_layout->setContentsMargins(0, 0, 0, 0);
    row_layout->setSpacing(10);
    QLabel *thumbnail = new QLabel(row);
    thumbnail->setFixedSize(28, 28);
    thumbnail->setPixmap(Rounded(library_->SongCover(song, 56), 28, 3));
    row_layout->addWidget(thumbnail);
    QVBoxLayout *text = new QVBoxLayout;
    text->setSpacing(4);
    QLabel *title = Kit::Label(song.title(), 12, QFont::DemiBold, u"rtSectionTitle"_s, row);
    title->setMinimumWidth(10);
    text->addWidget(title);
    if (state.status == DownloadState::Status::Downloading) {
      QFrame *bar = new QFrame(row);
      bar->setObjectName(u"rtProgressTrack"_s);
      bar->setFixedHeight(3);
      QFrame *fill = new QFrame(bar);
      fill->setObjectName(u"rtProgressFill"_s);
      fill->setGeometry(0, 0, (kPanelWidth - 120) * state.percent / 100, 3);
      text->addWidget(bar);
    }
    row_layout->addLayout(text, 1);
    QString status;
    switch (state.status) {
      case DownloadState::Status::Downloading: status = QString::number(state.percent) + u'%'; break;
      case DownloadState::Status::Queued: status = tr("Queued"); break;
      case DownloadState::Status::Added: status = tr("Added"); break;
      case DownloadState::Status::Failed: status = tr("Failed"); break;
      case DownloadState::Status::None: break;
    }
    QLabel *status_label = Kit::Label(status, 11, QFont::Normal, state.status == DownloadState::Status::Downloading || state.status == DownloadState::Status::Failed ? u"rtAccentText"_s : u"rtSecondary"_s, row);
    row_layout->addWidget(status_label);
    downloads_layout_->addWidget(row);
  }

  // Retry failed: tries every failed song again.
  SongList failed;
  for (const Song &song : std::as_const(download_list_)) {
    if (State(song).status == DownloadState::Status::Failed) failed << song;
  }
  if (!failed.isEmpty()) {
    QPushButton *retry = Kit::Pill(tr("Retry %n failed", "", static_cast<int>(failed.count())), this, u"refresh"_s, true);
    QObject::connect(retry, &QPushButton::clicked, this, [this, failed]() { Download(failed); });
    downloads_layout_->addWidget(retry);
  }

}

void YouTubePage::UpdateSaveSettings() {

  if (!service_ || !service_->downloader()) return;
  const YouTubeMusicDownloader::Options &options = service_->downloader()->options();
  switch (options.format) {
    case YouTubeMusicSettings::DownloadFormat::OriginalM4A: setting_format_->setText(u"M4A · AAC"_s); break;
    case YouTubeMusicSettings::DownloadFormat::Opus: setting_format_->setText(u"Opus"_s); break;
    case YouTubeMusicSettings::DownloadFormat::MP3: setting_format_->setText(u"MP3"_s); break;
  }
  QString directory = QDir::toNativeSeparators(service_->downloader()->DownloadDirectory());
  const QString home = QDir::toNativeSeparators(QDir::homePath());
  if (directory.startsWith(home)) directory = u"~"_s + directory.mid(home.length());
  setting_directory_->setText(QFontMetrics(setting_directory_->font()).elidedText(directory.isEmpty() ? tr("Not set") : directory, Qt::ElideMiddle, 160));
  setting_directory_->setToolTip(directory);

}

// ---------------------------------------------------------------------------------------------------------------------
// Album and artist views

QWidget *YouTubePage::BuildAlbumView() {

  QWidget *view = new QWidget(views_);
  QVBoxLayout *layout = new QVBoxLayout(view);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  // Hero: cover, ALBUM · YOUTUBE MUSIC, title, artist · year · songs, Play and Download album.
  QHBoxLayout *hero = new QHBoxLayout;
  hero->setSpacing(28);
  album_cover_ = new QLabel(view);
  album_cover_->setFixedSize(200, 200);
  hero->addWidget(album_cover_, 0, Qt::AlignTop);
  QVBoxLayout *info = new QVBoxLayout;
  info->setSpacing(6);
  info->addStretch();
  album_overline_ = Kit::Overline(tr("Album · YouTube Music"), view);
  info->addWidget(album_overline_);
  album_title_ = Kit::Label(QString(), 48, QFont::ExtraBold, u"rtHeroTitle"_s, view);
  album_title_->setWordWrap(true);
  info->addWidget(album_title_);
  QHBoxLayout *meta = new QHBoxLayout;
  meta->setSpacing(8);
  album_artist_ = new QPushButton(view);
  album_artist_->setObjectName(u"rtWhiteLink"_s);
  album_artist_->setFont(Theme::Font(14, QFont::DemiBold));
  album_artist_->setCursor(Qt::PointingHandCursor);
  QObject::connect(album_artist_, &QPushButton::clicked, this, [this]() { if (!album_artist_id_.isEmpty()) host_->ShowYouTubeArtist(album_artist_id_); });
  album_meta_ = Kit::Label(QString(), 14, QFont::Normal, u"rtSecondary"_s, view);
  meta->addWidget(album_artist_);
  meta->addWidget(album_meta_);
  meta->addStretch();
  info->addLayout(meta);
  info->addSpacing(12);
  QHBoxLayout *buttons = new QHBoxLayout;
  buttons->setSpacing(10);
  QPushButton *play = Kit::Pill(tr("Play"), view, u"play"_s, true);
  play->setObjectName(u"rtBigPill"_s);
  QPushButton *shuffle = Kit::Pill(tr("Shuffle"), view, u"shuffle"_s);
  shuffle->setObjectName(u"rtBigPill"_s);
  QPushButton *download = Kit::Pill(tr("Download album"), view, u"download"_s);
  download->setObjectName(u"rtBigPill"_s);
  QObject::connect(play, &QPushButton::clicked, this, [this]() { Play(album_songs_, 0); });
  QObject::connect(shuffle, &QPushButton::clicked, this, [this]() { if (!album_songs_.isEmpty()) host_->PlaySongs(album_songs_, 0, true); });
  QObject::connect(download, &QPushButton::clicked, this, [this]() { Download(album_songs_); });
  buttons->addWidget(play);
  buttons->addWidget(shuffle);
  buttons->addWidget(download);
  buttons->addSpacing(8);
  QLabel *album_link = Kit::Label(u"<a href=\"#\" style=\"color:#A6A6AD; text-decoration:none;\">%1 ↗</a>"_s.arg(tr("Open on YouTube Music")), 12, QFont::DemiBold, u"rtLink"_s, view);
  QObject::connect(album_link, &QLabel::linkActivated, this, [this]() { if (!album_browse_id_.isEmpty()) QDesktopServices::openUrl(QUrl(u"https://music.youtube.com/browse/"_s + album_browse_id_)); });
  buttons->addWidget(album_link);
  buttons->addStretch();
  info->addLayout(buttons);
  hero->addLayout(info, 1);
  layout->addLayout(hero);
  layout->addSpacing(18);
  album_status_ = Kit::Label(QString(), 13, QFont::Normal, u"rtSecondary"_s, view);
  layout->addWidget(album_status_);
  album_tracks_ = new YouTubeResultsView(this, view);
  album_tracks_->setColumnHidden(static_cast<int>(YouTubeResultsModel::Column::Album), true);  // It's this album.
  layout->addWidget(album_tracks_, 1);
  QObject::connect(library_, &Library::CoverLoaded, this, [this](const QString &key) {
    if (album_songs_.isEmpty() || Library::SongCoverKey(album_songs_.first()) != key) return;
    album_cover_->setPixmap(Rounded(library_->SongCover(album_songs_.first(), 400), 200, 4));
    Q_EMIT BackdropColorsChanged();
  });
  QObject::connect(library_, &Library::CoverLoaded, album_tracks_->viewport(), qOverload<>(&QWidget::update));
  return view;

}

QWidget *YouTubePage::BuildArtistView() {

  QWidget *view = new QWidget(views_);
  QVBoxLayout *layout = new QVBoxLayout(view);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(4);
  layout->addWidget(Kit::Overline(tr("Artist · YouTube Music"), view));
  artist_title_ = Kit::Label(QString(), 56, QFont::ExtraBold, u"rtHeroTitle"_s, view);
  artist_title_->setWordWrap(true);
  layout->addWidget(artist_title_);
  artist_meta_ = Kit::Label(QString(), 14, QFont::Normal, u"rtSecondary"_s, view);
  layout->addWidget(artist_meta_);
  QLabel *artist_link = Kit::Label(u"<a href=\"#\" style=\"color:#A6A6AD; text-decoration:none;\">%1 ↗</a>"_s.arg(tr("Open on YouTube Music")), 12, QFont::DemiBold, u"rtLink"_s, view);
  QObject::connect(artist_link, &QLabel::linkActivated, this, [this]() { if (!artist_id_.isEmpty()) QDesktopServices::openUrl(QUrl(u"https://music.youtube.com/channel/"_s + artist_id_)); });
  layout->addSpacing(6);
  layout->addWidget(artist_link);
  layout->addSpacing(18);

  artist_grid_ = new QWidget;
  artist_grid_->setObjectName(u"rtBrowsePage"_s);
  artist_grid_layout_ = new QGridLayout(artist_grid_);
  artist_grid_layout_->setContentsMargins(0, 0, 12, 12);
  artist_grid_layout_->setHorizontalSpacing(22);
  artist_grid_layout_->setVerticalSpacing(22);
  QScrollArea *area = new QScrollArea(view);
  area->setObjectName(u"rtPageScroll"_s);
  area->setWidgetResizable(true);
  area->setFrameShape(QFrame::NoFrame);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidget(artist_grid_);
  layout->addWidget(area, 1);
  return view;

}

QWidget *YouTubePage::ArtistAlbumCard(const YouTubeMusicParser::Album &album, QWidget *parent) {

  // A cover with title and "Album · 2021", which opens the album.
  constexpr int kSize = 170;
  Song cover_song;
  cover_song.set_album(album.title);
  cover_song.set_art_automatic(album.thumbnail);
  QWidget *card = new QWidget(parent);
  card->setFixedWidth(kSize);
  QVBoxLayout *layout = new QVBoxLayout(card);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(3);
  QLabel *cover = new QLabel(card);
  cover->setFixedSize(kSize, kSize);
  cover->setPixmap(Rounded(library_->SongCover(cover_song, kSize * 2), kSize, 4));
  const QString cover_key = Library::SongCoverKey(cover_song);
  QObject::connect(library_, &Library::CoverLoaded, cover, [this, cover, cover_song, cover_key](const QString &key) {
    if (key == cover_key) cover->setPixmap(Rounded(library_->SongCover(cover_song, kSize * 2), kSize, 4));
  });
  layout->addWidget(cover);
  layout->addSpacing(6);
  QLabel *title = Kit::Label(album.title, 14, QFont::DemiBold, u"rtSectionTitle"_s, card);
  title->setText(QFontMetrics(title->font()).elidedText(album.title, Qt::ElideRight, kSize));
  title->setToolTip(album.title);
  layout->addWidget(title);
  QStringList meta;
  meta << (album.type.isEmpty() ? tr("Album") : album.type);
  if (album.year > 0) meta << QString::number(album.year);
  layout->addWidget(Kit::Label(meta.join(u" · "_s), 12, QFont::Normal, u"rtTertiary"_s, card));
  const QString browse_id = album.browse_id;
  new ClickFilter(cover, [this, browse_id]() { host_->ShowYouTubeAlbum(browse_id); });
  new ClickFilter(title, [this, browse_id]() { host_->ShowYouTubeAlbum(browse_id); });
  return card;

}

bool YouTubePage::showing_search() const { return views_->currentWidget() == search_view_; }

void YouTubePage::ShowSearch() {
  views_->setCurrentWidget(search_view_);
  Q_EMIT BackdropColorsChanged();
}

void YouTubePage::ShowAlbum(const QString &browse_id) {

  views_->setCurrentIndex(1);
  if (browse_id == album_browse_id_ && !album_songs_.isEmpty()) {
    Q_EMIT BackdropColorsChanged();
    return;
  }
  album_browse_id_ = browse_id;
  album_songs_.clear();
  album_artist_id_.clear();
  album_tracks_->results_model()->SetSongs(SongList());
  album_cover_->setPixmap(Rounded(Library::Placeholder(browse_id, 400), 200, 4));
  album_title_->setText(QString());
  album_artist_->setText(QString());
  album_meta_->setText(QString());
  album_status_->setText(tr("Loading the album…"));
  album_status_->show();
  album_request_id_ = service_ ? service_->BrowseAlbum(browse_id) : -1;
  Q_EMIT BackdropColorsChanged();

}

void YouTubePage::AlbumBrowsed(const int id, const YouTubeMusicParser::Album &album, const SongList &songs, const QString &error) {

  if (id != album_request_id_) return;
  album_request_id_ = -1;
  album_songs_ = songs;
  if (!error.isEmpty() && songs.isEmpty()) {
    album_status_->setText(error);
    return;
  }
  album_status_->hide();
  album_title_->setText(album.title);
  album_title_->setFont(Theme::Font(album.title.length() > 28 ? 34 : 48, QFont::ExtraBold));
  album_overline_->setText((album.type.isEmpty() ? tr("Album") : album.type).toUpper() + u" · "_s + tr("YouTube Music").toUpper());
  const QString artist = YouTubeMusicParser::JoinArtists(album.artists);
  album_artist_->setText(QString(artist).replace(u'&', u"&&"_s));
  album_artist_id_ = album.artists.isEmpty() ? QString() : album.artists.first().id;
  album_artist_->setEnabled(!album_artist_id_.isEmpty());
  QStringList meta;
  if (album.year > 0) meta << QString::number(album.year);
  meta << (songs.count() == 1 ? tr("1 song") : tr("%1 songs").arg(songs.count()));
  qint64 length = 0;
  for (const Song &song : songs) length += qMax(0LL, song.length_nanosec());
  if (length > 0) meta << tr("%1 min").arg(length / 1000000000LL / 60);
  album_meta_->setText(u"·  "_s + meta.join(u"  ·  "_s));
  album_tracks_->results_model()->SetSongs(songs);
  if (!songs.isEmpty()) album_cover_->setPixmap(Rounded(library_->SongCover(songs.first(), 400), 200, 4));
  Q_EMIT BackdropColorsChanged();

}

void YouTubePage::ShowArtist(const QString &artist_id) {

  views_->setCurrentIndex(2);
  Q_EMIT BackdropColorsChanged();
  if (artist_id == artist_id_ && artist_request_id_ == -1 && artist_grid_layout_->count() > 0) return;
  artist_id_ = artist_id;
  while (QLayoutItem *item = artist_grid_layout_->takeAt(0)) {
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }
  artist_title_->setText(property("artist_name").toString());
  artist_meta_->setText(tr("Loading the discography…"));
  artist_request_id_ = service_ ? service_->BrowseArtist(artist_id) : -1;

}

void YouTubePage::ArtistBrowsed(const int id, const QList<YouTubeMusicParser::Album> &albums, const QString &error) {

  if (id != artist_request_id_) return;
  artist_request_id_ = -1;
  if (albums.isEmpty()) {
    artist_meta_->setText(error);
    return;
  }
  // The name comes with the albums when the artist was opened from somewhere without it.
  for (const YouTubeMusicParser::Album &album : albums) {
    for (const YouTubeMusicParser::Artist &artist : album.artists) {
      if (artist.id == artist_id_ && !artist.name.isEmpty()) artist_title_->setText(artist.name);
    }
  }
  if (artist_title_->text().isEmpty() && !albums.first().artists.isEmpty()) artist_title_->setText(albums.first().artists.first().name);
  int singles = 0;
  for (const YouTubeMusicParser::Album &album : albums) singles += album.type.compare("Album"_L1, Qt::CaseInsensitive) == 0 ? 0 : 1;
  artist_meta_->setText(tr("%1 albums · %2 singles and EPs").arg(albums.count() - singles).arg(singles));
  constexpr int kColumns = 5;
  for (int i = 0; i < albums.count(); ++i) {
    artist_grid_layout_->addWidget(ArtistAlbumCard(albums[i], artist_grid_), i / kColumns, i % kColumns, Qt::AlignTop | Qt::AlignLeft);
  }
  artist_grid_layout_->setRowStretch(static_cast<int>((albums.count() + kColumns - 1) / kColumns), 1);
  artist_grid_layout_->setColumnStretch(kColumns, 1);

}

void YouTubePage::OpenAlbumOf(const Song &song) {
  if (!song.album_id().isEmpty()) host_->ShowYouTubeAlbum(song.album_id());
}

void YouTubePage::OpenArtistOf(const Song &song) {
  if (song.artist_id().isEmpty()) return;
  setProperty("artist_name", song.artist().section(u", "_s, 0, 0));
  host_->ShowYouTubeArtist(song.artist_id());
}

GradientColors YouTubePage::BackdropColors() const {
  // The album view takes the cover's colours, the other views are warm.
  if (views_ && views_->currentIndex() == 1 && !album_songs_.isEmpty()) return Backdrop::ColorsFromImage(library_->SongCoverImage(album_songs_.first()));
  return Backdrop::WarmColors();
}

}  // namespace RyTunes
