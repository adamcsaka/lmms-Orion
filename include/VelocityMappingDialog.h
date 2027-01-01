/*
 * VelocityMappingDialog.h - editor for velocity-to-control mappings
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

#ifndef LMMS_GUI_VELOCITY_MAPPING_DIALOG_H
#define LMMS_GUI_VELOCITY_MAPPING_DIALOG_H

#include <QDialog>
#include <QList>

#include "InstrumentTrack.h"

class QComboBox;
class QSpinBox;
class QTableWidget;

namespace lmms::gui
{

//! Editor for the per-track control mappings. Any automatable control anywhere
//! in the project can be bound to a trigger source: the note's velocity,
//! panning, key, length or detuning, or a MIDI CC / pitch bend / channel
//! pressure. Several mappings can drive one control additively.
class VelocityMappingDialog : public QDialog
{
	Q_OBJECT
public:
	//! \a presetTarget, when given, adds a ready-made row bound to that
	//! model (used by the "Connect to VMAP" control context menus).
	explicit VelocityMappingDialog( InstrumentTrack* track,
		QWidget* parent = nullptr, AutomatableModel* presetTarget = nullptr );

	void accept() override;

private:
	jo_id_t resolvedId( const InstrumentTrack::VelocityMapping& mapping ) const;
	void addRow( const InstrumentTrack::VelocityMapping& mapping = {} );
	void fillSourceCombo( QComboBox* combo,
		InstrumentTrack::MappingTriggerType type ) const;

	InstrumentTrack* m_track;
	QList<AutomatableModel*> m_models;
	QTableWidget* m_table;
};

} // namespace lmms::gui

#endif // LMMS_GUI_VELOCITY_MAPPING_DIALOG_H
