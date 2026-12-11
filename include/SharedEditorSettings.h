/*
 * SharedEditorSettings.h - settings shared between editor windows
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

#ifndef LMMS_GUI_SHARED_EDITOR_SETTINGS_H
#define LMMS_GUI_SHARED_EDITOR_SETTINGS_H

#include <QObject>
#include <QVector>

namespace lmms::gui
{

//! Editing settings shared between the Song Editor, the Pattern Editor and
//! the Piano Roll: the editing grid and the horizontal zoom.
/*! Each setting can be linked or unlinked on its own. While linked, changing
 *  the value in one editor changes it in the others; while unlinked, every
 *  editor keeps its own value. The shared grid is limited to the grid sizes
 *  all editors can represent. */
class SharedEditorSettings : public QObject
{
	Q_OBJECT
public:
	static SharedEditorSettings* instance();

	// -- editing grid --
	bool isGridLinked() const { return m_gridLinked; }
	void setGridLinked( bool linked );

	int gridTicks() const { return m_gridTicks; }
	void setGridTicks( int ticks );

	//! Grid sizes the editors can represent, in ticks.
	const QVector<int>& availableGridTicks() const { return m_availableGridTicks; }

	// -- horizontal zoom --
	bool isZoomLinked() const { return m_zoomLinked; }
	void setZoomLinked( bool linked );

	//! Horizontal zoom, in pixels per bar.
	int pixelsPerBar() const { return m_pixelsPerBar; }
	void setPixelsPerBar( int pixelsPerBar );

signals:
	void gridTicksChanged( int ticks );
	void gridLinkedChanged( bool linked );
	void pixelsPerBarChanged( int pixelsPerBar );
	void zoomLinkedChanged( bool linked );

private:
	SharedEditorSettings();

	bool m_gridLinked;
	int m_gridTicks;
	QVector<int> m_availableGridTicks;

	bool m_zoomLinked;
	int m_pixelsPerBar;
};


//! Convenience accessor
inline SharedEditorSettings* sharedEditorSettings() { return SharedEditorSettings::instance(); }

} // namespace lmms::gui

#endif // LMMS_GUI_SHARED_EDITOR_SETTINGS_H
