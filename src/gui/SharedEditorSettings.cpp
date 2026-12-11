/*
 * SharedEditorSettings.cpp - settings shared between editor windows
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

#include "SharedEditorSettings.h"

#include <algorithm>
#include <cstdlib>

#include "ConfigManager.h"
#include "TimePos.h"

namespace lmms::gui
{

namespace
{
constexpr int MinZoomPixelsPerBar = 8;
constexpr int MaxZoomPixelsPerBar = 1024;
}


SharedEditorSettings* SharedEditorSettings::instance()
{
	static SharedEditorSettings settings;
	return &settings;
}


SharedEditorSettings::SharedEditorSettings() :
	m_gridLinked( true ),
	m_gridTicks( DefaultTicksPerBar / 4 ),
	m_availableGridTicks{
		DefaultTicksPerBar / 16, DefaultTicksPerBar / 8,
		DefaultTicksPerBar / 4, DefaultTicksPerBar / 2,
		DefaultTicksPerBar },
	m_zoomLinked( true ),
	m_pixelsPerBar( 128 )
{
	auto* config = ConfigManager::inst();
	m_gridLinked = config->value( "ui", "sharedgridlinked", "1" ).toInt();
	m_gridTicks = config->value( "ui", "sharedgrid", QString::number( m_gridTicks ) ).toInt();
	m_zoomLinked = config->value( "ui", "sharedzoomlinked", "1" ).toInt();
	m_pixelsPerBar = config->value( "ui", "sharedzoom", QString::number( m_pixelsPerBar ) ).toInt();
}


void SharedEditorSettings::setGridLinked( bool linked )
{
	if ( m_gridLinked == linked ) { return; }
	m_gridLinked = linked;
	ConfigManager::inst()->setValue( "ui", "sharedgridlinked", QString::number( m_gridLinked ) );
	emit gridLinkedChanged( m_gridLinked );
}


void SharedEditorSettings::setGridTicks( int ticks )
{
	// Snap to a grid size the editors can represent.
	const auto it = std::min_element( m_availableGridTicks.begin(), m_availableGridTicks.end(),
		[ticks]( int a, int b ) { return std::abs( a - ticks ) < std::abs( b - ticks ); } );
	if ( it == m_availableGridTicks.end() || *it == m_gridTicks ) { return; }

	m_gridTicks = *it;
	ConfigManager::inst()->setValue( "ui", "sharedgrid", QString::number( m_gridTicks ) );
	emit gridTicksChanged( m_gridTicks );
}


void SharedEditorSettings::setZoomLinked( bool linked )
{
	if ( m_zoomLinked == linked ) { return; }
	m_zoomLinked = linked;
	ConfigManager::inst()->setValue( "ui", "sharedzoomlinked", QString::number( m_zoomLinked ) );
	emit zoomLinkedChanged( m_zoomLinked );
}


void SharedEditorSettings::setPixelsPerBar( int pixelsPerBar )
{
	const int clamped = std::clamp( pixelsPerBar, MinZoomPixelsPerBar, MaxZoomPixelsPerBar );
	if ( clamped == m_pixelsPerBar ) { return; }

	m_pixelsPerBar = clamped;
	ConfigManager::inst()->setValue( "ui", "sharedzoom", QString::number( m_pixelsPerBar ) );
	emit pixelsPerBarChanged( m_pixelsPerBar );
}


} // namespace lmms::gui
