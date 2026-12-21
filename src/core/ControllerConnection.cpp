/*
 * ControllerConnection.cpp - implementation of class controller connection
 *            which handles the link between AutomatableModels and controllers
 *
 * Copyright (c) 2008 Paul Giblock <drfaygo/at/gmail.com>
 * Copyright (c) 2010 Tobias Doerffel <tobydox/at/users.sourceforge.net>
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
#include <QObject>

#include <algorithm>
#include <cmath>

#include "AudioEngine.h"
#include "Engine.h"
#include "Song.h"
#include "ControllerConnection.h"

namespace lmms
{


ControllerConnectionVector ControllerConnection::s_connections;



ControllerConnection::ControllerConnection(Controller * _controller) :
	m_controller( nullptr ),
	m_controllerId( -1 ),
	m_ownsController(false),
	m_shapedBuffer( Engine::audioEngine()->framesPerPeriod() ),
	m_lastShapedPeriod( -1 ),
	m_modAmountModel( std::make_unique<FloatModel>( 1.0f, 0.0f, 4.0f, 0.01f, nullptr, tr( "Modulation amount" ) ) ),
	m_modPhaseModel( std::make_unique<FloatModel>( 0.0f, 0.0f, 360.0f, 1.0f, nullptr, tr( "Modulation phase" ) ) ),
	m_modSpeedModel( std::make_unique<FloatModel>( 1.0f, 0.01f, 16.0f, 0.01f, nullptr, tr( "Modulation speed" ) ) ),
	m_modBaseModel( std::make_unique<FloatModel>( 0.0f, -1.0f, 1.0f, 0.01f, nullptr, tr( "Modulation base" ) ) ),
	m_modInvert( false ),
	m_freePhase( 0.0f )
{
	if( _controller != nullptr )
	{
		setController( _controller );
	}
	else
	{
		m_controller = Controller::create( Controller::ControllerType::Dummy,
									nullptr );
	}
	s_connections.push_back(this);
}




ControllerConnection::ControllerConnection( int _controllerId ) :
	m_controller( Controller::create( Controller::ControllerType::Dummy, nullptr ) ),
	m_controllerId( _controllerId ),
	m_ownsController( false ),
	m_shapedBuffer( Engine::audioEngine()->framesPerPeriod() ),
	m_lastShapedPeriod( -1 ),
	m_modAmountModel( std::make_unique<FloatModel>( 1.0f, 0.0f, 4.0f, 0.01f, nullptr, tr( "Modulation amount" ) ) ),
	m_modPhaseModel( std::make_unique<FloatModel>( 0.0f, 0.0f, 360.0f, 1.0f, nullptr, tr( "Modulation phase" ) ) ),
	m_modSpeedModel( std::make_unique<FloatModel>( 1.0f, 0.01f, 16.0f, 0.01f, nullptr, tr( "Modulation speed" ) ) ),
	m_modBaseModel( std::make_unique<FloatModel>( 0.0f, -1.0f, 1.0f, 0.01f, nullptr, tr( "Modulation base" ) ) ),
	m_modInvert( false ),
	m_freePhase( 0.0f )
{
	s_connections.push_back(this);
}




ControllerConnection::~ControllerConnection()
{
	// Destroy the shaping models (and the nested controller connections they
	// may own) while their controllers are still alive.
	m_modAmountModel.reset();
	m_modPhaseModel.reset();
	m_modSpeedModel.reset();
	m_modBaseModel.reset();

	if( m_controller && m_controller->type() != Controller::ControllerType::Dummy )
	{
		m_controller->removeConnection( this );
	}

	auto it = std::find(s_connections.begin(), s_connections.end(), this);
	if (it != s_connections.end()) { s_connections.erase(it); };

	if( m_ownsController )
	{
		delete m_controller;
	}
}




void ControllerConnection::setController( int /*_controllerId*/ )
{
}




void ControllerConnection::setController( Controller * _controller )
{
	if( m_ownsController && m_controller )
	{
		delete m_controller;
		m_controller = nullptr;
	}

	if( m_controller && m_controller->type() != Controller::ControllerType::Dummy )
	{
		m_controller->removeConnection( this );
		Controller::requestGuiUpdate();
	}

	if( !_controller )
	{
		m_controller = Controller::create( Controller::ControllerType::Dummy, nullptr );
	}
	else
	{
		m_controller = _controller;
	}
	m_controllerId = -1;

	if( _controller->type() != Controller::ControllerType::Dummy )
	{
		_controller->addConnection( this );
		QObject::connect( _controller, SIGNAL(valueChanged()),
				this, SIGNAL(valueChanged()), Qt::DirectConnection );
		Controller::requestGuiUpdate();
	}

	m_ownsController =
		(_controller->type() == Controller::ControllerType::Midi);

	// If we don't own the controller, allow deletion of controller
	// to delete the connection
	if( !m_ownsController ) {
		QObject::connect( _controller, SIGNAL(destroyed()),
				this, SLOT(deleteConnection()));
	}
}



inline void ControllerConnection::setTargetName( const QString & _name )
{
	m_targetName = _name;
	if( m_controller )
	{
	//	m_controller->getMidiPort()->setName( _name );
	}
}



/*
 * A connection may not be finalized.  This means, the connection should exist,
 * but the controller does not yet exist.  This happens when loading.  Even
 * loading connections last won't help, since there can be connections BETWEEN
 * controllers. So, we remember the controller-ID and use a dummyController
 * instead.  Once the song is loaded, finalizeConnections() connects to the proper controllers
 */
void ControllerConnection::finalizeConnections()
{
	for (auto i = std::size_t{0}; i < s_connections.size(); ++i)
	{
		ControllerConnection * c = s_connections[i];
		if (!c->isFinalized() && static_cast<std::size_t>(c->m_controllerId) < Engine::getSong()->controllers().size())
		{
			c->setController( Engine::getSong()->
					controllers().at( c->m_controllerId ) );
		}
		else if (c->getController()->type() == Controller::ControllerType::Dummy)
		{
			delete c;
			--i;
		}
	}
}




void ControllerConnection::saveSettings( QDomDocument & _doc, QDomElement & _this )
{
	if( Engine::getSong() )
	{
		if( m_ownsController )
		{
			m_controller->saveState( _doc, _this );
		}
		else
		{
			const auto& controllers = Engine::getSong()->controllers();
			const auto it = std::find(controllers.begin(), controllers.end(), m_controller);
			if (it != controllers.end())
			{
				const int id = std::distance(controllers.begin(), it);
				_this.setAttribute("id", id);
			}
		}
	}

	_this.setAttribute( "mod_amount", m_modAmountModel->value() );
	_this.setAttribute( "mod_phase", m_modPhaseModel->value() );
	_this.setAttribute( "mod_speed", m_modSpeedModel->value() );
	_this.setAttribute( "mod_invert", m_modInvert ? 1 : 0 );
	_this.setAttribute( "mod_base", m_modBaseModel->value() );
	_this.setAttribute( "mod_enabled", m_modEnabled ? 1 : 0 );

	// The shaping parameters are models of their own, so store them (and any
	// controller connections attached to them) in a child element. Nested
	// modulation is thus saved recursively to any depth. The legacy
	// attributes above are kept for older versions reading the file.
	QDomElement modulation = _doc.createElement( "modulation" );
	_this.appendChild( modulation );
	m_modAmountModel->saveSettings( _doc, modulation, "amount" );
	m_modPhaseModel->saveSettings( _doc, modulation, "phase" );
	m_modSpeedModel->saveSettings( _doc, modulation, "speed" );
	m_modBaseModel->saveSettings( _doc, modulation, "base" );
}




void ControllerConnection::loadSettings( const QDomElement & _this )
{
	// An owned controller is stored inline as a child element with a type
	// attribute. Skip the <modulation> child (shaping models) when looking
	// for it.
	QDomElement controllerElement;
	for( QDomElement e = _this.firstChildElement(); !e.isNull(); e = e.nextSiblingElement() )
	{
		if( e.hasAttribute( "type" ) )
		{
			controllerElement = e;
			break;
		}
	}

	if( !controllerElement.isNull() )
	{
		setController( Controller::create( controllerElement, Engine::getSong() ) );
	}
	else
	{
		m_controllerId = _this.attribute( "id", "-1" ).toInt();
		if( m_controllerId < 0 )
		{
			qWarning( "controller index invalid\n" );
			m_controllerId = -1;
		}

		if (!Engine::getSong()->isLoadingProject()
			&& m_controllerId != -1
			&& static_cast<std::size_t>(m_controllerId) < Engine::getSong()->controllers().size())
		{
			setController( Engine::getSong()->
					controllers().at( m_controllerId ) );
		}
		else
		{
			m_controller = Controller::create( Controller::ControllerType::Dummy, nullptr );
		}
	}

	// New format: the shaping parameters (with their own controller
	// connections) live in a <modulation> child.
	const QDomElement modulation = _this.firstChildElement( "modulation" );
	if( !modulation.isNull() )
	{
		m_modAmountModel->loadSettings( modulation, "amount" );
		m_modPhaseModel->loadSettings( modulation, "phase" );
		m_modSpeedModel->loadSettings( modulation, "speed" );
		m_modBaseModel->loadSettings( modulation, "base" );
		m_modInvert = _this.attribute( "mod_invert", "0" ).toInt() != 0;
	}
	// Legacy format: everything was stored in attributes.
	else if( _this.hasAttribute( "mod_amount" ) )
	{
		setModulation( _this.attribute( "mod_amount" ).toFloat(),
					   _this.attribute( "mod_phase", "0" ).toFloat(),
					   _this.attribute( "mod_speed", "1" ).toFloat(),
					   _this.attribute( "mod_invert", "0" ).toInt() != 0,
					   _this.attribute( "mod_base", "0" ).toFloat() );
	}

	// Connections saved before the enable flag existed keep modulating.
	m_modEnabled = _this.attribute( "mod_enabled", "1" ).toInt() != 0;
}


void ControllerConnection::setModulation( float amount, float phaseDeg, float speed, bool invert, float base )
{
	m_modAmountModel->setValue( std::clamp( amount, 0.0f, 4.0f ) );
	float phase = std::fmod( phaseDeg, 360.0f );
	if( phase < 0.0f ) { phase += 360.0f; }
	m_modPhaseModel->setValue( phase );
	m_modSpeedModel->setValue( std::clamp( speed, 0.01f, 16.0f ) );
	m_modInvert = invert;
	m_modBaseModel->setValue( std::clamp( base, -1.0f, 1.0f ) );
	m_lastShapedPeriod = -1; // force buffer regeneration
}


void ControllerConnection::ensureShapedBuffer()
{
	const long period = Controller::runningPeriods();
	if( m_lastShapedPeriod == period ) { return; }
	m_lastShapedPeriod = period;

	const int n = m_shapedBuffer.length();
	float * dst = m_shapedBuffer.values();

	Controller * c = m_controller;
	// Shaping parameters are models: a controller attached to them shapes the
	// modulation itself (nested modulation, any depth).
	const float modAmount = m_modAmountModel->value();
	const float modPhase = m_modPhaseModel->value();
	const float modSpeed = m_modSpeedModel->value();
	const float modBase = m_modBaseModel->value();
	const bool ownPhase = m_modEnabled && c != nullptr &&
		c->supportsPhaseModulation() &&
		( modPhase != 0.0f || modSpeed != 1.0f );
	const bool shape = m_modEnabled &&
		( modAmount != 1.0f || m_modInvert || modBase != 0.0f );

	// Fast path: unmodified passthrough of the controller's own buffer
	if( !ownPhase && !shape )
	{
		ValueBuffer * src = c ? c->valueBuffer() : nullptr;
		if( src != nullptr )
		{
			const float * s = src->values();
			const int m = std::min( n, src->length() );
			for( int i = 0; i < m; ++i ) { dst[i] = s[i]; }
			for( int i = m; i < n; ++i ) { dst[i] = 0.5f; }
		}
		else
		{
			m_shapedBuffer.fill( 0.5f );
		}
		return;
	}

	const float sign = m_modInvert ? -1.0f : 1.0f;

	if( ownPhase && c->supportsPhaseModulation() )
	{
		// Per-connection waveform evolution: the connection keeps its own
		// phase, derived from song position (synced LFOs) or accumulated
		// locally (free-running LFOs), so seeks stay sample-accurate.
		const float spc = std::max( c->samplesPerCycle(), 1.0f );
		const float inc = modSpeed / spc;
		float startPhase;
		if( c->isFreeRunning() )
		{
			startPhase = m_freePhase;
		}
		else
		{
			const f_cnt_t frames = Engine::getSong() ? Engine::getSong()->getFrames() : 0;
			startPhase = std::fmod( ( static_cast<float>( frames ) / spc ) * modSpeed +
									modPhase / 360.0f, 1.0f );
			if( startPhase < 0.0f ) { startPhase += 1.0f; }
		}

		for( int i = 0; i < n; ++i )
		{
			float p = startPhase + i * inc;
			p -= std::floor( p );
			const float s = 0.5f + ( c->valueAtPhase( p ) - 0.5f ) * modAmount * sign + modBase;
			dst[i] = std::clamp( s, 0.0f, 1.0f );
		}

		if( c->isFreeRunning() )
		{
			m_freePhase = startPhase + n * inc;
			m_freePhase -= std::floor( m_freePhase );
		}
	}
	else
	{
		ValueBuffer * src = c ? c->valueBuffer() : nullptr;
		const float * s = src ? src->values() : nullptr;
		for( int i = 0; i < n; ++i )
		{
			const float v = s ? s[i] : 0.5f;
			dst[i] = std::clamp( 0.5f + ( v - 0.5f ) * modAmount * sign + modBase, 0.0f, 1.0f );
		}
	}
}


void ControllerConnection::deleteConnection()
{
	delete this;
}



} // namespace lmms
