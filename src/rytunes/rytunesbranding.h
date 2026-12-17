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

#ifndef RYTUNESBRANDING_H
#define RYTUNESBRANDING_H

#include <QTranslator>
#include <QString>

// ryTunes branding.
// Only the name users see changes: the application and organization names, settings, database and cache paths stay "Strawberry",
// so existing settings and collections keep working and the fork stays easy to rebase.
namespace RyTunes {

constexpr char kDisplayName[] = "ryTunes";
constexpr char kSourceUrl[] = "https://github.com/ryanmah/strawberry";

// Replaces "Strawberry" with "ryTunes" in user interface strings that have no translation, so upstream strings and .ui files stay unchanged.
// Installed before the language translations, so a real translation always wins and only untranslated (English) strings are rebranded.
class BrandingTranslator : public QTranslator {
  Q_OBJECT

 public:
  explicit BrandingTranslator(QObject *parent = nullptr);

  QString translate(const char *context, const char *source_text, const char *disambiguation = nullptr, const int n = -1) const override;
  bool isEmpty() const override { return false; }

  // Public for the tests.
  static QString Rebrand(const QString &text);
};

}  // namespace RyTunes

#endif  // RYTUNESBRANDING_H
