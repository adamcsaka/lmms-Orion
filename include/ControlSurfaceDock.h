/*
 * ControlSurfaceDock.h - dockable live view of the shortcut controls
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

#ifndef LMMS_GUI_CONTROL_SURFACE_DOCK_H
#define LMMS_GUI_CONTROL_SURFACE_DOCK_H

#include <QDockWidget>
#include <QStringList>

class QCheckBox;

namespace lmms::gui
{

class ControlLayout;

//! Dockable panel that shows the controls behind the shortcut system as
//! live widgets. It can stay open next to the editors while playing or
//! editing, packs many controls per row and lets the user rearrange them by
//! dragging their handles. The arrangement is remembered between sessions.
class ControlSurfaceDock : public QDockWidget
{
	Q_OBJECT
public:
	explicit ControlSurfaceDock( QWidget* parent = nullptr );

public slots:
	void rebuild();

protected:
	void showEvent( QShowEvent* event ) override;

private:
	void loadSettings();
	void saveOrder() const;
	void reorder( const QString& draggedId, const QString& targetId );
	QStringList orderedTargetIds() const;

	QCheckBox* m_showAllCheck = nullptr;
	QWidget* m_rowsWidget = nullptr;
	ControlLayout* m_flow = nullptr;
	QStringList m_order; //!< user-defined target order
	bool m_rebuilding = false;
};

} // namespace lmms::gui

#endif // LMMS_GUI_CONTROL_SURFACE_DOCK_H
