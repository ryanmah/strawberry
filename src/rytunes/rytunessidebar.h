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

#ifndef RYTUNESSIDEBAR_H
#define RYTUNESSIDEBAR_H

#include <QWidget>
#include <QMap>
#include <QList>
#include <QString>

class QVBoxLayout;
class QLabel;
class QToolButton;
class QButtonGroup;

namespace RyTunes {

// The left navigation of the ryTunes main window: brand row, navigation items in sections, smart playlists, and Settings at the bottom.
// It collapses to icons only. It doesn't know what the items show, MainWindowShell connects ItemActivated to the views.
class Sidebar : public QWidget {
  Q_OBJECT

 public:
  explicit Sidebar(QWidget *parent = nullptr);

  static constexpr int kWidth = 240;
  static constexpr int kCollapsedWidth = 76;

  // Adds an overline section label, like "MY COLLECTION".
  void AddSection(const QString &label);
  // Adds a navigation item. The icon is a theme icon name, see RyTunes::Theme::IconPath().
  void AddItem(const QString &key, const QString &label, const QString &icon);
  void SetItemVisible(const QString &key, const bool visible);

  // Replaces the items of the smart playlists section, the keys are "smart:<row>".
  void SetSmartPlaylists(const QList<QPair<QString, QString>> &label_and_icon);

  void SetCurrent(const QString &key);
  QString current() const { return current_; }

  bool collapsed() const { return collapsed_; }
  void SetCollapsed(const bool collapsed);

 Q_SIGNALS:
  void ItemActivated(const QString &key);
  void SettingsClicked();
  void CollapsedChanged(const bool collapsed);

 private:
  QToolButton *CreateButton(const QString &key, const QString &label, const QString &icon);
  void UpdateButton(QToolButton *button);

  QVBoxLayout *items_layout_;
  QLabel *brand_icon_;
  QLabel *brand_label_;
  QToolButton *collapse_button_;
  QToolButton *settings_button_;
  QButtonGroup *group_;
  QMap<QString, QToolButton*> buttons_;
  QList<QLabel*> sections_;
  QLabel *smart_section_;
  QList<QToolButton*> smart_buttons_;
  QString current_;
  bool collapsed_;
};

}  // namespace RyTunes

#endif  // RYTUNESSIDEBAR_H
