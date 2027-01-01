/*
 * Note.cpp - implementation of class note
 *
 * Copyright (c) 2004-2014 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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


#include <QDomElement>

#include <cmath>

#include "Note.h"
#include "DetuningHelper.h"
#include "LocaleHelper.h"
#include "VolumeHelper.h"
#include "PanningHelper.h"

namespace lmms
{


Note::Note( const TimePos & length, const TimePos & pos,
		int key, volume_t volume, panning_t panning,
						std::shared_ptr<DetuningHelper> detuning,
						std::shared_ptr<VolumeHelper> volumeAutomation,
						std::shared_ptr<PanningHelper> panningAutomation ) :
	m_selected( false ),
	m_oldKey(std::clamp(key, 0, NumKeys)),
	m_oldPos( pos ),
	m_oldLength( length ),
	m_isPlaying( false ),
	m_key(std::clamp(key, 0, NumKeys)),
	m_volume(std::clamp(volume, MinVolume, MaxVolume)),
	m_panning(std::clamp(panning, PanningLeft, PanningRight)),
	m_length( length ),
	m_pos(pos),
	m_detuning(std::move(detuning)),
	m_volumeAutomation(std::move(volumeAutomation)),
	m_panningAutomation(std::move(panningAutomation))
{
}




Note::Note( const Note & note ) :
	SerializingObject( note ),
	m_selected( note.m_selected ),
	m_oldKey( note.m_oldKey ),
	m_oldPos( note.m_oldPos ),
	m_oldLength( note.m_oldLength ),
	m_isPlaying( note.m_isPlaying ),
	m_key( note.m_key),
	m_volume( note.m_volume ),
	m_panning( note.m_panning ),
	m_length( note.m_length ),
	m_pos( note.m_pos ),
	m_detuning(note.m_detuning),
	m_volumeAutomation(note.m_volumeAutomation),
	m_panningAutomation(note.m_panningAutomation),
	m_noteColor(note.m_noteColor),
	m_triggerValues(note.m_triggerValues),
	m_type(note.m_type)
{
}

Note& Note::operator=(const Note& note)
{
	m_selected = note.m_selected;
	m_oldKey = note.m_oldKey;
	m_oldPos = note.m_oldPos;
	m_oldLength = note.m_oldLength;
	m_isPlaying = note.m_isPlaying;
	m_key = note.m_key;
	m_volume = note.m_volume;
	m_panning = note.m_panning;
	m_length = note.m_length;
	m_pos = note.m_pos;
	m_type = note.m_type;
	m_detuning = note.m_detuning;
	m_volumeAutomation = note.m_volumeAutomation;
	m_panningAutomation = note.m_panningAutomation;
	m_noteColor = note.m_noteColor;
	m_triggerValues = note.m_triggerValues;

	return *this;
}


Note* Note::clone() const
{
	Note* newNote = new Note(*this);
	if (newNote->m_detuning != nullptr)
	{
		newNote->m_detuning = std::make_shared<DetuningHelper>(*newNote->m_detuning);
	}
	if (newNote->m_volumeAutomation != nullptr)
	{
		newNote->m_volumeAutomation = std::make_shared<VolumeHelper>(*newNote->m_volumeAutomation);
	}
	if (newNote->m_panningAutomation != nullptr)
	{
		newNote->m_panningAutomation = std::make_shared<PanningHelper>(*newNote->m_panningAutomation);
	}
	return newNote;
}



Note::~Note()
{
}




void Note::setLength( const TimePos & length )
{
	m_length = length;
}




void Note::setPos( const TimePos & pos )
{
	m_pos = pos;
}




void Note::setKey( const int key )
{
	const int k = std::clamp(key, 0, NumKeys - 1);
	m_key = k;
}




void Note::setVolume( volume_t volume )
{
	const volume_t v = std::clamp(volume, MinVolume, MaxVolume);
	m_volume = v;
}




void Note::setPanning( panning_t panning )
{
	const panning_t p = std::clamp(panning, PanningLeft, PanningRight);
	m_panning = p;
}




TimePos Note::quantized( const TimePos & m, const int qGrid )
{
	float p = ( (float) m / qGrid );
	if( p - floorf( p ) < 0.5f )
	{
		return static_cast<int>( p ) * qGrid;
	}
	return static_cast<int>( p + 1 ) * qGrid;
}




void Note::quantizeLength( const int qGrid )
{
	setLength( quantized( length(), qGrid ) );
	if( length() == 0 )
	{
		setLength( qGrid );
	}
}




void Note::quantizePos( const int qGrid )
{
	setPos( quantized( pos(), qGrid ) );
}




void Note::saveSettings( QDomDocument & doc, QDomElement & parent )
{
	parent.setAttribute( "key", m_key );
	// "vol" stays an integer for compatibility with older versions; the
	// fractional part (internal float precision) goes to "volf" when present.
	parent.setAttribute( "vol", static_cast<int>( std::lround( m_volume ) ) );
	if( std::fabs( m_volume - std::lround( m_volume ) ) > 0.0001f )
	{
		parent.setAttribute( "volf", QString::number( m_volume, 'f', 3 ) );
	}
	parent.setAttribute( "pan", m_panning );
	parent.setAttribute( "len", m_length );
	parent.setAttribute( "pos", m_pos );
	parent.setAttribute("type", static_cast<int>(m_type));
	if( m_noteColor.isValid() )
	{
		parent.setAttribute("color", m_noteColor.name(QColor::HexArgb));
	}

	if( m_detuning && m_length )
	{
		m_detuning->saveSettings( doc, parent );
	}
	if( m_volumeAutomation && m_length )
	{
		m_volumeAutomation->saveSettings( doc, parent );
	}
	if( m_panningAutomation && m_length )
	{
		m_panningAutomation->saveSettings( doc, parent );
	}

	for( const auto& [key, value] : m_triggerValues )
	{
		QDomElement element = doc.createElement( "triggervalue" );
		element.setAttribute( "k", key );
		element.setAttribute( "v", QString::number( value, 'f', 4 ) );
		parent.appendChild( element );
	}
}




void Note::loadSettings( const QDomElement & _this )
{
	const int oldKey = _this.attribute( "tone" ).toInt() + _this.attribute( "oct" ).toInt() * KeysPerOctave;
	m_key = std::max(oldKey, _this.attribute("key").toInt());
	m_volume = _this.attribute( "vol" ).toInt();
	if( _this.hasAttribute( "volf" ) )
	{
		m_volume = std::clamp( LocaleHelper::toFloat( _this.attribute( "volf" ) ), MinVolume, MaxVolume );
	}
	m_panning = _this.attribute( "pan" ).toInt();
	m_length = _this.attribute( "len" ).toInt();
	m_pos = _this.attribute( "pos" ).toInt();
	// Default m_type value is 0, which corresponds to RegularNote
	static_assert(0 == static_cast<int>(Type::Regular));
	m_type = static_cast<Type>(_this.attribute("type", "0").toInt());
	const QString colorName = _this.attribute("color");
	if( !colorName.isEmpty() )
	{
		m_noteColor = QColor(colorName);
	}

	// Each inline curve is stored as <automationclip><detuning|volume>...</...></...>.
	// Only create the helpers whose curve is actually present in the file, so
	// old projects with a detuning curve do not gain an empty volume one.
	for( QDomElement autoClip = _this.firstChildElement( "automationclip" );
		!autoClip.isNull(); autoClip = autoClip.nextSiblingElement( "automationclip" ) )
	{
		const QDomElement detuningElement = autoClip.firstChildElement( "detuning" );
		if( !detuningElement.isNull() )
		{
			createDetuning();
			m_detuning->automationClip()->loadSettings( detuningElement );
		}
		const QDomElement volumeElement = autoClip.firstChildElement( "volume" );
		if( !volumeElement.isNull() )
		{
			createVolumeAutomation();
			m_volumeAutomation->automationClip()->loadSettings( volumeElement );
		}
		const QDomElement panningElement = autoClip.firstChildElement( "panning" );
		if( !panningElement.isNull() )
		{
			createPanningAutomation();
			m_panningAutomation->automationClip()->loadSettings( panningElement );
		}
	}

	for( QDomElement element = _this.firstChildElement( "triggervalue" );
		!element.isNull(); element = element.nextSiblingElement( "triggervalue" ) )
	{
		m_triggerValues[element.attribute( "k" ).toInt()] =
			std::clamp( LocaleHelper::toFloat( element.attribute( "v" ) ), 0.0f, 1.0f );
	}
}


std::optional<float> Note::triggerValue( int key ) const
{
	const auto it = m_triggerValues.find( key );
	if( it == m_triggerValues.end() ) { return std::nullopt; }
	return it->second;
}




void Note::setTriggerValue( int key, float value )
{
	m_triggerValues[key] = std::clamp( value, 0.0f, 1.0f );
}




void Note::clearTriggerValue( int key )
{
	m_triggerValues.erase( key );
}


AutomationClip* Note::parameterCurve(ParameterType paramType) const
{
	switch (paramType)
	{
	case ParameterType::Detuning:
		if (detuning() != nullptr)
		{
			return detuning()->automationClip();
		}
		break;
	case ParameterType::Volume:
		if (volumeAutomation() != nullptr)
		{
			return volumeAutomation()->automationClip();
		}
		break;
	case ParameterType::Panning:
		if (panningAutomation() != nullptr)
		{
			return panningAutomation()->automationClip();
		}
		break;
	}
	return nullptr;
}


void Note::createParameterCurve( ParameterType paramType )
{
	switch (paramType)
	{
	case ParameterType::Detuning:
		createDetuning();
		break;
	case ParameterType::Volume:
		createVolumeAutomation();
		break;
	case ParameterType::Panning:
		createPanningAutomation();
		break;
	}
}


bool Note::hasParameterInfo( ParameterType paramType ) const
{
	switch (paramType)
	{
	case ParameterType::Detuning:
		return hasDetuningInfo();
	case ParameterType::Volume:
		return hasVolumeInfo();
	case ParameterType::Panning:
		return hasPanningInfo();
	}
	return false;
}


void Note::createDetuning()
{
	if( m_detuning == nullptr )
	{
		m_detuning = std::make_shared<DetuningHelper>();
		(void) m_detuning->automationClip();
		m_detuning->setRange( -MaxDetuning, MaxDetuning, 0.5f );
		m_detuning->automationClip()->setProgressionType( AutomationClip::ProgressionType::Linear );
	}
}




bool Note::hasDetuningInfo() const
{
	return m_detuning && m_detuning->hasAutomation();
}




void Note::createVolumeAutomation()
{
	if( m_volumeAutomation == nullptr )
	{
		m_volumeAutomation = std::make_shared<VolumeHelper>();
		(void) m_volumeAutomation->automationClip();
		m_volumeAutomation->setRange( MinVolume, MaxVolume, 1.0f );
		m_volumeAutomation->automationClip()->setProgressionType( AutomationClip::ProgressionType::Linear );
	}
}




bool Note::hasVolumeInfo() const
{
	return m_volumeAutomation && m_volumeAutomation->hasAutomation();
}




void Note::createPanningAutomation()
{
	if( m_panningAutomation == nullptr )
	{
		m_panningAutomation = std::make_shared<PanningHelper>();
		(void) m_panningAutomation->automationClip();
		m_panningAutomation->setRange( PanningLeft, PanningRight, 1.0f );
		m_panningAutomation->automationClip()->setProgressionType( AutomationClip::ProgressionType::Linear );
	}
}




bool Note::hasPanningInfo() const
{
	return m_panningAutomation && m_panningAutomation->hasAutomation();
}



bool Note::withinRange(int tickStart, int tickEnd) const
{
	return pos().getTicks() >= tickStart && pos().getTicks() <= tickEnd
		&& length().getTicks() != 0;
}




std::optional<NoteBounds> boundsForNotes(const NoteVector& notes)
{
	if (notes.empty()) { return std::nullopt; }

	TimePos start = notes.front()->pos();
	TimePos end = start;
	int lower = notes.front()->key();
	int upper = lower;

	for (const Note* note: notes)
	{
		// TODO should we assume that NoteVector is always sorted correctly,
		// so first() always has the lowest time position?
		start = std::min(start, note->pos());
		end = std::max(end, note->endPos());
		lower = std::min(lower, note->key());
		upper = std::max(upper, note->key());
	}

	return NoteBounds{start, end, lower, upper};
}


} // namespace lmms
