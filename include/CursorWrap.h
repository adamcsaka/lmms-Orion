/*
 * CursorWrap.h - hidden, pinned cursor for endless relative drags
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
 * License along with this program (see COPYING); if not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_CURSOR_WRAP_H
#define LMMS_GUI_CURSOR_WRAP_H

#include <QApplication>
#include <QCursor>
#include <QGuiApplication>
#include <QPoint>

namespace lmms::gui
{

//! Hides the mouse cursor while a control is dragged and keeps it pinned at
//! the press position, so a drag never reaches a screen edge.
/*! The old screen-edge wrapping warped the visible cursor across the screen
 *  every time it touched the top/bottom edge. The synthetic mouse-move events
 *  that QCursor::setPos() generates (and the widget-local coordinate change
 *  caused by jumping hundreds of pixels) occasionally produced huge deltas,
 *  i.e. the value jumped.
 *
 *  This helper instead switches to a blank cursor and immediately puts the
 *  (now invisible) cursor back to the anchor point after every movement.
 *  Callers only consume the returned incremental delta, so the control value
 *  depends on relative mouse motion alone - never on the screen size, edge
 *  proximity, monitor layout or DPI scaling. When the drag ends the cursor is
 *  put back to the anchor and made visible again, so it reappears where it
 *  disappeared. */
class HiddenDragCursor
{
public:
	HiddenDragCursor() = default;
	~HiddenDragCursor() { end(); }

	HiddenDragCursor(const HiddenDragCursor&) = delete;
	HiddenDragCursor& operator=(const HiddenDragCursor&) = delete;

	//! Start a hidden drag anchored at the given global cursor position.
	void begin( const QPoint& globalPos )
	{
		if( m_active || QGuiApplication::instance() == nullptr ) { return; }
		m_active = true;
		m_anchor = globalPos;
		m_lastPos = globalPos;
		QApplication::setOverrideCursor( Qt::BlankCursor );
	}

	//! Returns the mouse movement (global pixels) since the previous call and
	//! pins the invisible cursor back at the anchor. A zero delta is returned
	//! for synthetic events caused by the pinning itself.
	QPoint takeDelta( const QPoint& globalPos )
	{
		if( !m_active ) { return QPoint(); }
		const QPoint delta = globalPos - m_lastPos;
		// Update the reference BEFORE moving the cursor: QCursor::setPos()
		// may deliver a mouse-move event synchronously, which must then see
		// a zero delta instead of the distance across the screen.
		m_lastPos = m_anchor;
		if( globalPos != m_anchor )
		{
			QCursor::setPos( m_anchor );
		}
		return delta;
	}

	//! End the drag: put the cursor back where it disappeared and show it.
	void end()
	{
		if( !m_active ) { return; }
		m_active = false;
		if( QGuiApplication::instance() == nullptr ) { return; }
		QCursor::setPos( m_anchor );
		QApplication::restoreOverrideCursor();
	}

	bool isActive() const { return m_active; }
	const QPoint& anchor() const { return m_anchor; }

private:
	QPoint m_anchor;
	QPoint m_lastPos;
	bool m_active = false;
};

} // namespace lmms::gui

#endif // LMMS_GUI_CURSOR_WRAP_H
