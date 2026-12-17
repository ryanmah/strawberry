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

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QButtonGroup>
#include <QScrollArea>
#include <QIcon>
#include <QTransform>

#include "rytunestheme.h"
#include "rytunesbranding.h"
#include "rytunessidebar.h"

using namespace Qt::Literals::StringLiterals;

namespace RyTunes {

namespace {

QIcon ThemeIcon(const QString &name) {

  // Normal is the secondary text color, hover (Active) and checked are white.
  QIcon icon;
  icon.addFile(Theme::IconPath(name), QSize(20, 20), QIcon::Normal, QIcon::Off);
  icon.addFile(Theme::IconPath(name + u"-active"_s), QSize(20, 20), QIcon::Active, QIcon::Off);
  icon.addFile(Theme::IconPath(name + u"-active"_s), QSize(20, 20), QIcon::Normal, QIcon::On);
  icon.addFile(Theme::IconPath(name + u"-active"_s), QSize(20, 20), QIcon::Active, QIcon::On);
  return icon;

}

}  // namespace

Sidebar::Sidebar(QWidget *parent)
    : QWidget(parent),
      items_layout_(nullptr),
      brand_icon_(new QLabel(this)),
      brand_label_(new QLabel(QLatin1String(kDisplayName), this)),
      collapse_button_(new QToolButton(this)),
      settings_button_(nullptr),
      group_(new QButtonGroup(this)),
      smart_section_(nullptr),
      collapsed_(false) {

  setObjectName(u"rtSidebar"_s);
  setAttribute(Qt::WA_StyledBackground, true);
  setFixedWidth(kWidth);

  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 18, 12, 14);
  layout->setSpacing(0);

  // Brand row: Saturn icon, "ryTunes", collapse button.
  QHBoxLayout *brand_layout = new QHBoxLayout;
  brand_layout->setContentsMargins(4, 0, 0, 14);
  brand_layout->setSpacing(10);
  brand_icon_->setObjectName(u"rtBrandIcon"_s);
  brand_icon_->setPixmap(QIcon(u":/icons/48x48/strawberry.png"_s).pixmap(26, 26));
  brand_icon_->setFixedSize(26, 26);
  brand_label_->setObjectName(u"rtBrand"_s);
  brand_label_->setFont(Theme::Font(19, QFont::ExtraBold));
  collapse_button_->setObjectName(u"rtCollapse"_s);
  collapse_button_->setIcon(ThemeIcon(u"collapse"_s));
  collapse_button_->setIconSize(QSize(18, 18));
  collapse_button_->setFixedSize(36, 36);
  collapse_button_->setToolTip(tr("Collapse the sidebar"));
  brand_layout->addWidget(brand_icon_);
  brand_layout->addWidget(brand_label_);
  brand_layout->addStretch();
  brand_layout->addWidget(collapse_button_);
  layout->addLayout(brand_layout);

  // The items scroll when there are many smart playlists.
  QScrollArea *scroll_area = new QScrollArea(this);
  scroll_area->setObjectName(u"rtSidebarScroll"_s);
  scroll_area->setWidgetResizable(true);
  scroll_area->setFrameShape(QFrame::NoFrame);
  scroll_area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  QWidget *items = new QWidget(scroll_area);
  items->setObjectName(u"rtSidebarItems"_s);
  items_layout_ = new QVBoxLayout(items);
  items_layout_->setContentsMargins(0, 0, 0, 0);
  items_layout_->setSpacing(2);
  items_layout_->addStretch();
  scroll_area->setWidget(items);
  layout->addWidget(scroll_area, 1);

  // Settings is pinned to the bottom.
  settings_button_ = CreateButton(u"settings"_s, tr("Settings"), u"settings"_s);
  settings_button_->setCheckable(false);
  layout->addWidget(settings_button_);

  group_->setExclusive(true);

  QObject::connect(collapse_button_, &QToolButton::clicked, this, [this]() { SetCollapsed(!collapsed_); });
  QObject::connect(settings_button_, &QToolButton::clicked, this, &Sidebar::SettingsClicked);

}

QToolButton *Sidebar::CreateButton(const QString &key, const QString &label, const QString &icon) {

  QToolButton *button = new QToolButton(this);
  button->setObjectName(u"rtSidebarItem"_s);
  button->setProperty("key", key);
  button->setProperty("label", label);
  button->setText(u"  "_s + label);  // QSS has no icon spacing for tool buttons.
  button->setIcon(ThemeIcon(icon));
  button->setIconSize(QSize(20, 20));
  button->setCheckable(true);
  button->setAutoRaise(true);
  button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  button->setFont(Theme::Font(14, QFont::DemiBold));
  button->setFocusPolicy(Qt::TabFocus);
  QObject::connect(button, &QToolButton::clicked, this, [this, button, key]() {
    if (!button->isCheckable()) return;  // Settings opens a window, it's not a place in the sidebar.
    SetCurrent(key);
    Q_EMIT ItemActivated(key);
  });
  return button;

}

void Sidebar::AddSection(const QString &label) {

  QLabel *section = new QLabel(label.toUpper(), this);
  section->setObjectName(u"rtOverline"_s);
  QFont font = Theme::Font(11, QFont::Bold);
  font.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
  section->setFont(font);
  section->setContentsMargins(12, 20, 0, 6);
  items_layout_->insertWidget(items_layout_->count() - 1, section);
  sections_ << section;
  if (collapsed_) section->hide();

}

void Sidebar::AddItem(const QString &key, const QString &label, const QString &icon) {

  QToolButton *button = CreateButton(key, label, icon);
  items_layout_->insertWidget(items_layout_->count() - 1, button);
  group_->addButton(button);
  buttons_.insert(key, button);
  UpdateButton(button);

}

void Sidebar::SetItemVisible(const QString &key, const bool visible) {
  if (QToolButton *button = buttons_.value(key)) button->setVisible(visible);
}

void Sidebar::SetSmartPlaylists(const QList<QPair<QString, QString>> &label_and_icon) {

  for (QToolButton *button : std::as_const(smart_buttons_)) {
    buttons_.remove(button->property("key").toString());
    group_->removeButton(button);
    button->deleteLater();
  }
  smart_buttons_.clear();

  if (!smart_section_) {
    AddSection(tr("Smart playlists"));
    smart_section_ = sections_.last();
  }
  smart_section_->setVisible(!label_and_icon.isEmpty() && !collapsed_);

  int insert_at = items_layout_->indexOf(smart_section_) + 1;
  for (int i = 0; i < label_and_icon.count(); ++i) {
    const QString key = u"smart:"_s + QString::number(i);
    QToolButton *button = CreateButton(key, label_and_icon[i].first, label_and_icon[i].second);
    button->setFont(Theme::Font(14, QFont::Medium));
    items_layout_->insertWidget(insert_at++, button);
    group_->addButton(button);
    buttons_.insert(key, button);
    smart_buttons_ << button;
    UpdateButton(button);
  }

}

void Sidebar::SetCurrent(const QString &key) {

  current_ = key;
  if (QToolButton *button = buttons_.value(key)) {
    button->setChecked(true);
  }
  else if (QAbstractButton *checked = group_->checkedButton()) {
    // Nothing in the sidebar is current, like when Now Playing or the queue is shown.
    group_->setExclusive(false);
    checked->setChecked(false);
    group_->setExclusive(true);
  }

}

void Sidebar::UpdateButton(QToolButton *button) {

  const QString label = button->property("label").toString();
  if (collapsed_) {
    button->setText(QString());
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setToolTip(label);
  }
  else {
    button->setText(u"  "_s + label);  // QSS has no icon spacing for tool buttons.
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setToolTip(QString());
  }

}

void Sidebar::SetCollapsed(const bool collapsed) {

  if (collapsed_ == collapsed) return;
  collapsed_ = collapsed;

  setFixedWidth(collapsed ? kCollapsedWidth : kWidth);
  brand_label_->setVisible(!collapsed);
  brand_icon_->setVisible(!collapsed);
  for (QLabel *section : std::as_const(sections_)) {
    section->setVisible(!collapsed && (section != smart_section_ || !smart_buttons_.isEmpty()));
  }
  for (QToolButton *button : std::as_const(buttons_)) UpdateButton(button);
  UpdateButton(settings_button_);

  // The « turns into » when collapsed.
  collapse_button_->setIcon(collapsed ? QIcon(QIcon(Theme::IconPath(u"collapse"_s)).pixmap(36, 36).transformed(QTransform().rotate(180))) : ThemeIcon(u"collapse"_s));
  collapse_button_->setToolTip(collapsed ? tr("Expand the sidebar") : tr("Collapse the sidebar"));

  Q_EMIT CollapsedChanged(collapsed);

}

}  // namespace RyTunes
