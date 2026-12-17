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

#ifndef RYTUNESSETTINGSDIALOG_H
#define RYTUNESSETTINGSDIALOG_H

#include <QObject>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStyledItemDelegate>

class QDialog;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class Ui_SettingsDialog;

namespace RyTunes {

// Restyles Strawberry's settings dialog for the ryTunes Dark theme (screens 20–26):
// a "Search settings" pill above the navigation, overline group headers and no icons in the navigation, a one-line description under the page title, and Cancel · Apply · OK in the footer.
// The pages themselves are untouched, they get the card look from the stylesheet.
class SettingsDialogStyler : public QObject {
  Q_OBJECT

 public:
  using PageList = QList<QPair<QTreeWidgetItem*, QWidget*>>;
  explicit SettingsDialogStyler(QDialog *dialog, Ui_SettingsDialog *ui, const PageList &pages);

  // Text shown under the page title, keyed by the page's class name.
  static QString Description(const QWidget *page);

 private Q_SLOTS:
  void CurrentItemChanged(QTreeWidgetItem *item);
  void Search(const QString &text);

 private:
  void SetUpNavigation();
  void SetUpHeader();
  void SetUpFooter();
  QString SearchText(QWidget *page) const;

 private:
  QDialog *dialog_;
  Ui_SettingsDialog *ui_;
  PageList pages_;
  QMap<QTreeWidgetItem*, QString> search_text_;
  QLineEdit *search_;
  QLabel *description_;
};

// Navigation items: overline group headers, text-only rows with a rounded selection.
class SettingsNavDelegate : public QStyledItemDelegate {
  Q_OBJECT

 public:
  explicit SettingsNavDelegate(QObject *parent = nullptr);
  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &idx) const override;
  QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &idx) const override;
};

}  // namespace RyTunes

#endif  // RYTUNESSETTINGSDIALOG_H
