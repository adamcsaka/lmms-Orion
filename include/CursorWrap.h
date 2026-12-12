/*
 * CursorWrap.h - screen-edge cursor wrapping for infinite drags
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_CURSOR_WRAP_H
#define LMMS_GUI_CURSOR_WRAP_H

#include <QGuiApplication>
#include <QPoint>
#include <QRect>
#include <QScreen>

#include <optional>

namespace lmms::gui
{

//! Cursor position to warp to when an infinite vertical drag reaches a screen
//! edge, or std::nullopt when no wrap is needed.
/*! This is the long-standing v16.0 logic: the screen under the cursor is used,
 *  falling back to the primary screen when `screenAt` returns nothing (for
 *  example exactly on a monitor boundary). The fallback matters - without it
 *  the cursor can reach an edge where no screen is reported and the drag then
 *  stops because no further mouse events arrive. */
inline std::optional<QPoint> verticalWrapTarget( const QPoint& globalPos,
	int edgeMargin = 4, int inset = 10 )
{
	QScreen* screen = QGuiApplication::screenAt( globalPos );
	if( screen == nullptr ) { screen = QGuiApplication::primaryScreen(); }
	if( screen == nullptr ) { return std::nullopt; }

	const QRect geom = screen->geometry();
	if( globalPos.y() <= geom.top() + edgeMargin )
	{
		return QPoint( globalPos.x(), geom.bottom() - inset );
	}
	if( globalPos.y() >= geom.bottom() - edgeMargin )
	{
		return QPoint( globalPos.x(), geom.top() + inset );
	}
	return std::nullopt;
}

} // namespace lmms::gui

#endif // LMMS_GUI_CURSOR_WRAP_H
