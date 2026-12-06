/*
    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#ifndef THEMEICON_H
#define THEMEICON_H

#include <QIcon>
#include <QPixmap>
#include <QString>

// Icons from the desktop's icon theme (e.g. Breeze), falling back to the
// images bundled with Twinkle (in :/icons/images/) when the theme does not
// provide them.
//
// name:             freedesktop.org / Breeze icon name, e.g. "call-start"
// fallback:         file name of the bundled image, e.g. "invite.png"
// disabledFallback: optional bundled image for the disabled state; theme
//                   icons generate their own disabled state.

QIcon themeIcon(const QString &name, const QString &fallback,
		const QString &disabledFallback = QString());

// A pixmap of a theme icon, at the size of the bundled fallback image so that
// layouts do not change.  If disabled is true, the disabled state is used.
QPixmap themePixmap(const QString &name, const QString &fallback,
		    const QString &disabledFallback = QString(),
		    bool disabled = false);

#endif
