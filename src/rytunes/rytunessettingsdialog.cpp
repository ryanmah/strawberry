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

#include <QDialog>
#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QGroupBox>
#include <QAbstractButton>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QIcon>
#include <QHash>

#include "ui_settingsdialog.h"
#include "settings/settingsdialog.h"

#include "rytunessettingsdialog.h"
#include "rytunestheme.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

constexpr int kNavWidth = 230;
constexpr int kItemHeight = 30;
constexpr int kHeaderHeight = 34;

}  // namespace

SettingsDialogStyler::SettingsDialogStyler(QDialog *dialog, Ui_SettingsDialog *ui, const PageList &pages)
    : QObject(dialog),
      dialog_(dialog),
      ui_(ui),
      pages_(pages),
      search_(nullptr),
      description_(nullptr) {

  dialog_->resize(1060, 760);

  SetUpNavigation();
  SetUpHeader();
  SetUpFooter();

  QObject::connect(ui_->list, &QTreeWidget::currentItemChanged, this, &SettingsDialogStyler::CurrentItemChanged);
  CurrentItemChanged(ui_->list->currentItem());

}

void SettingsDialogStyler::SetUpNavigation() {

  // Text-only items: the page icons go, the group headers become overlines.
  QTreeWidget *list = ui_->list;
  for (const QPair<QTreeWidgetItem*, QWidget*> &page : std::as_const(pages_)) {
    page.first->setIcon(0, QIcon());
  }
  list->setItemDelegate(new SettingsNavDelegate(list));
  list->setIndentation(0);
  list->setRootIsDecorated(false);
  list->setFixedWidth(kNavWidth - 24);
  list->setObjectName(u"rtSettingsList"_s);

  // The navigation panel: search pill over the list.
  QHBoxLayout *dialog_layout = qobject_cast<QHBoxLayout*>(dialog_->layout());
  if (!dialog_layout) return;
  dialog_layout->setContentsMargins(0, 0, 0, 0);
  dialog_layout->setSpacing(0);

  QWidget *nav = new QWidget(dialog_);
  nav->setObjectName(u"rtSettingsNav"_s);
  nav->setAttribute(Qt::WA_StyledBackground, true);
  nav->setFixedWidth(kNavWidth);
  QVBoxLayout *nav_layout = new QVBoxLayout(nav);
  nav_layout->setContentsMargins(12, 16, 12, 12);
  nav_layout->setSpacing(10);

  search_ = new QLineEdit(nav);
  search_->setObjectName(u"rtSettingsSearch"_s);
  search_->setPlaceholderText(tr("Search settings"));
  search_->setClearButtonEnabled(true);
  search_->addAction(QIcon(Theme::IconPath(u"search"_s)), QLineEdit::LeadingPosition);
  QObject::connect(search_, &QLineEdit::textChanged, this, &SettingsDialogStyler::Search);

  const int index = dialog_layout->indexOf(list);
  dialog_layout->removeWidget(list);
  list->setParent(nav);
  nav_layout->addWidget(search_);
  nav_layout->addWidget(list, 1);
  dialog_layout->insertWidget(index < 0 ? 0 : index, nav);

  // Every label, check box, radio button and group title on each page can be searched for.
  for (const QPair<QTreeWidgetItem*, QWidget*> &page : std::as_const(pages_)) {
    search_text_.insert(page.first, page.first->text(0) + u'\n' + SearchText(page.second));
  }

}

void SettingsDialogStyler::SetUpHeader() {

  // Title (28/800) and a one-line description under it.
  ui_->line_2->hide();
  ui_->line_1->hide();
  ui_->title->setObjectName(u"rtSettingsTitle"_s);
  ui_->title->setFont(Theme::Font(28, QFont::ExtraBold));
  ui_->layout->setContentsMargins(32, 22, 32, 0);
  ui_->layout->setSpacing(4);

  description_ = new QLabel(dialog_);
  description_->setObjectName(u"rtSettingsDescription"_s);
  description_->setWordWrap(true);
  ui_->layout->insertWidget(ui_->layout->indexOf(ui_->title) + 1, description_);
  ui_->layout->insertSpacing(ui_->layout->indexOf(description_) + 1, 14);

}

void SettingsDialogStyler::SetUpFooter() {

  // Cancel · Apply · OK. No Qt button layout has this order, so the buttons move into their own row.
  // They stay owned by the button box for its signals, SettingsDialog::DialogButtonClicked still sees every click.
  QDialogButtonBox *box = ui_->buttonBox;
  QWidget *footer = new QWidget(dialog_);
  footer->setObjectName(u"rtSettingsFooter"_s);
  footer->setFixedHeight(64);
  QHBoxLayout *footer_layout = new QHBoxLayout(footer);
  footer_layout->setContentsMargins(0, 0, 0, 0);
  footer_layout->setSpacing(8);
  footer_layout->addStretch();
  for (const QDialogButtonBox::StandardButton standard_button : {QDialogButtonBox::Cancel, QDialogButtonBox::Apply, QDialogButtonBox::Ok}) {
    if (QPushButton *button = box->button(standard_button)) {
      button->setParent(footer);
      footer_layout->addWidget(button);
      // OK is the white primary button and stays the default, Qt would otherwise move "default" to the focused button.
      button->setAutoDefault(false);
      if (standard_button == QDialogButtonBox::Ok) {
        button->setProperty("primary", true);
        button->setDefault(true);
      }
    }
  }
  ui_->layout->replaceWidget(box, footer);
  box->hide();

}

void SettingsDialogStyler::CurrentItemChanged(QTreeWidgetItem *item) {

  if (!item || !description_) return;
  // SettingsDialog writes the title as rich text in bold, the font does the weight here.
  ui_->title->setText(item->text(0));
  for (const QPair<QTreeWidgetItem*, QWidget*> &page : std::as_const(pages_)) {
    if (page.first == item) {
      const QString description = Description(page.second);
      description_->setText(description);
      description_->setVisible(!description.isEmpty());
      break;
    }
  }

}

void SettingsDialogStyler::Search(const QString &text) {

  // Shows the pages that mention the text, and the group headers that still have pages.
  const QString term = text.trimmed();
  QTreeWidgetItem *first_match = nullptr;
  QTreeWidgetItem *root = ui_->list->invisibleRootItem();
  for (int i = 0; i < root->childCount(); ++i) {
    QTreeWidgetItem *category = root->child(i);
    bool any_visible = false;
    for (int j = 0; j < category->childCount(); ++j) {
      QTreeWidgetItem *item = category->child(j);
      const bool match = term.isEmpty() || search_text_.value(item).contains(term, Qt::CaseInsensitive);
      item->setHidden(!match);
      if (match) {
        any_visible = true;
        if (!first_match && (item->flags() & Qt::ItemIsSelectable)) first_match = item;
      }
    }
    category->setHidden(!any_visible);
  }

  QTreeWidgetItem *current = ui_->list->currentItem();
  if (first_match && (!current || current->isHidden())) {
    ui_->list->setCurrentItem(first_match);
  }

}

QString SettingsDialogStyler::SearchText(QWidget *page) const {

  QStringList texts;
  const QList<QLabel*> labels = page->findChildren<QLabel*>();
  for (const QLabel *label : labels) texts << label->text();
  const QList<QAbstractButton*> buttons = page->findChildren<QAbstractButton*>();
  for (const QAbstractButton *button : buttons) texts << button->text();
  const QList<QGroupBox*> groups = page->findChildren<QGroupBox*>();
  for (const QGroupBox *group : groups) texts << group->title();
  return texts.join(u'\n').remove(u'&');

}

QString SettingsDialogStyler::Description(const QWidget *page) {

  static const QHash<QString, const char*> descriptions{
    {u"BehaviourSettingsPage"_s, QT_TR_NOOP("How ryTunes starts, what clicking and double-clicking songs does, and the tray icon.")},
    {u"CollectionSettingsPage"_s, QT_TR_NOOP("Where your music lives and how the collection is kept up to date.")},
    {u"BackendSettingsPage"_s, QT_TR_NOOP("Audio output, buffering, ReplayGain, EBU R 128 and crossfading.")},
    {u"PlaylistSettingsPage"_s, QT_TR_NOOP("How playlists look, save and handle the songs you add.")},
    {u"ScrobblerSettingsPage"_s, QT_TR_NOOP("Send the songs you play to Last.fm, Libre.fm or ListenBrainz.")},
    {u"CoversSettingsPage"_s, QT_TR_NOOP("Where album covers come from and how they're saved.")},
    {u"LyricsSettingsPage"_s, QT_TR_NOOP("The sites lyrics are fetched from, in the order they're tried.")},
    {u"AcoustidSettingsPage"_s, QT_TR_NOOP("Identify songs by their audio fingerprint.")},
    {u"TranscoderSettingsPage"_s, QT_TR_NOOP("Encoder settings for converting your music to other formats.")},
    {u"NetworkProxySettingsPage"_s, QT_TR_NOOP("How ryTunes connects to the internet.")},
    {u"RyTunes::UpdatesSettingsPage"_s, QT_TR_NOOP("Updates, and the artist info shown on artist pages.")},
    {u"AppearanceSettingsPage"_s, QT_TR_NOOP("Style, colours, backgrounds and icons.")},
    {u"ContextSettingsPage"_s, QT_TR_NOOP("What the Now Playing screen shows and its fonts.")},
    {u"NotificationsSettingsPage"_s, QT_TR_NOOP("Pop-ups when the song changes or playback pauses.")},
    {u"GlobalShortcutsSettingsPage"_s, QT_TR_NOOP("Keyboard shortcuts that work in any application.")},
    {u"MoodbarSettingsPage"_s, QT_TR_NOOP("The mood bar shown in the seek bar.")},
    {u"WaveformSettingsPage"_s, QT_TR_NOOP("The waveform shown in the seek bar.")},
    {u"SubsonicSettingsPage"_s, QT_TR_NOOP("Stream from your Subsonic-compatible server.")},
    {u"TidalSettingsPage"_s, QT_TR_NOOP("Sign in to stream from Tidal.")},
    {u"SpotifySettingsPage"_s, QT_TR_NOOP("Sign in to stream from Spotify.")},
    {u"QobuzSettingsPage"_s, QT_TR_NOOP("Sign in to stream from Qobuz.")},
    {u"PlexSettingsPage"_s, QT_TR_NOOP("Stream from your Plex server.")},
    {u"YouTubeMusicSettingsPage"_s, QT_TR_NOOP("Search YouTube Music, play songs and download them into your collection.")},
    {u"JellyfinSettingsPage"_s, QT_TR_NOOP("Stream from your Jellyfin server.")},
    {u"RadioSettingsPage"_s, QT_TR_NOOP("Internet radio channels.")},
  };
  const char *description = descriptions.value(QString::fromLatin1(page->metaObject()->className()), nullptr);
  return description ? tr(description) : QString();

}

SettingsNavDelegate::SettingsNavDelegate(QObject *parent) : QStyledItemDelegate(parent) {}

QSize SettingsNavDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const {

  Q_UNUSED(option)
  const bool is_separator = idx.data(SettingsDialog::Role_IsSeparator).toBool();
  return QSize(kNavWidth - 24, is_separator ? kHeaderHeight : kItemHeight);

}

void SettingsNavDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const {

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QString text = idx.data().toString();

  if (idx.data(SettingsDialog::Role_IsSeparator).toBool()) {
    // GENERAL, USER INTERFACE, STREAMING
    QFont font = Theme::Font(11, QFont::Bold);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
    painter->setFont(font);
    painter->setPen(Theme::Color::kTextTertiary);
    painter->drawText(option.rect.adjusted(10, 10, -10, 0), Qt::AlignLeft | Qt::AlignVCenter, text.toUpper());
  }
  else {
    const bool selected = option.state & QStyle::State_Selected;
    const bool hover = option.state & QStyle::State_MouseOver;
    const bool enabled = idx.flags() & Qt::ItemIsEnabled;
    if (selected) {
      QPainterPath path;
      path.addRoundedRect(QRectF(option.rect).adjusted(0, 1, 0, -1), 6, 6);
      painter->fillPath(path, Theme::Color::kControl);
    }
    painter->setFont(Theme::Font(13, selected ? QFont::DemiBold : QFont::Medium));
    painter->setPen(!enabled ? Theme::Color::kTextTertiary : (selected || hover) ? Theme::Color::kTextPrimary : Theme::Color::kTextSecondary);
    painter->drawText(option.rect.adjusted(10, 0, -10, 0), Qt::AlignLeft | Qt::AlignVCenter, text);
  }

  painter->restore();

}

}  // namespace RyTunes
