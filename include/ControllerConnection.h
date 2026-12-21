/*
 * ControllerConnection.h - declaration of a controller connect, which
 *              provides a definition of the link between a controller and
 *              model, also handles deferred creation of links while
 *              loading project
 *
 * Copyright (c) 2008 Paul Giblock <pgllama/at/gmail.com>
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

#ifndef LMMS_CONTROLLER_CONNECTION_H
#define LMMS_CONTROLLER_CONNECTION_H

#include <QObject>

#include "AutomatableModel.h"
#include "Controller.h"
#include "JournallingObject.h"
#include "ValueBuffer.h"

#include <memory>
#include <vector>

namespace lmms
{

class ControllerConnection;

namespace gui
{
class ControllerConnectionDialog;
}

using ControllerConnectionVector = std::vector<ControllerConnection*>;

class LMMS_EXPORT ControllerConnection : public QObject, public JournallingObject
{
	Q_OBJECT
public:

	ControllerConnection(Controller * _controller);
	ControllerConnection( int _controllerId );

	~ControllerConnection() override;

	inline Controller * getController()
	{
		return m_controller;
	}

	void setController( Controller * _controller );

	inline void setController( int _controllerId );

	float currentValue( int _offset )
	{
		ensureShapedBuffer();
		return m_shapedBuffer.values()[ _offset ];
	}

	ValueBuffer * valueBuffer()
	{
		ensureShapedBuffer();
		return &m_shapedBuffer;
	}

	// Per-connection modulation shaping (Ableton-style): amount scales the
	// deviation around 0.5, base offsets the whole range, invert flips it,
	// phase/speed give periodic controllers (LFO) their own waveform
	// evolution per target.
	//
	// The shaping parameters are real models (not plain floats), so another
	// controller can be attached to them ("nested" modulation) and their
	// connections are saved with the connection. This works to any depth.
	void setModulation( float amount, float phaseDeg, float speed, bool invert, float base = 0.0f );
	FloatModel* modAmountModel() { return m_modAmountModel.get(); }
	FloatModel* modPhaseModel() { return m_modPhaseModel.get(); }
	FloatModel* modSpeedModel() { return m_modSpeedModel.get(); }
	FloatModel* modBaseModel() { return m_modBaseModel.get(); }
	float modAmount() const { return m_modAmountModel->value(); }
	float modPhase() const { return m_modPhaseModel->value(); }
	float modSpeed() const { return m_modSpeedModel->value(); }
	bool modInvert() const { return m_modInvert; }
	float modBase() const { return m_modBaseModel->value(); }

	// Master switch for the shaping above: when disabled the controller
	// value passes through untouched while the stored settings are kept.
	void setModulationEnabled( bool enabled ) { m_modEnabled = enabled; m_lastShapedPeriod = -1; }
	bool modEnabled() const { return m_modEnabled; }
	void setModulationInvert( bool invert ) { m_modInvert = invert; m_lastShapedPeriod = -1; }

	inline void setTargetName( const QString & _name );

	inline QString targetName() const
	{
		return m_targetName;
	}

	inline bool isFinalized()
	{
		return m_controllerId < 0;
	}

	static void finalizeConnections();

	void saveSettings( QDomDocument & _doc, QDomElement & _this ) override;
	void loadSettings( const QDomElement & _this ) override;

	static inline const QString classNodeName()
	{
		return "connection";
	}

	QString nodeName() const override
	{
		return classNodeName();
	}

public slots:
	void deleteConnection();

protected:
	void ensureShapedBuffer();

	//virtual controllerDialog * createDialog( QWidget * _parent );
	Controller * m_controller;
	QString m_targetName;
	int m_controllerId;

	bool m_ownsController;

	ValueBuffer m_shapedBuffer;
	long m_lastShapedPeriod;
	//! Shaping parameters. Owned here (no QObject parent) and destroyed
	//! before the controller they may be connected to.
	std::unique_ptr<FloatModel> m_modAmountModel;
	std::unique_ptr<FloatModel> m_modPhaseModel;
	std::unique_ptr<FloatModel> m_modSpeedModel;
	std::unique_ptr<FloatModel> m_modBaseModel;
	bool m_modInvert;
	bool m_modEnabled = true;
	float m_freePhase;

	static ControllerConnectionVector s_connections;

signals:
	// The value changed while the audio engine isn't running (i.e: MIDI CC)
	void valueChanged();

	friend class gui::ControllerConnectionDialog;
};


} // namespace lmms

#endif // LMMS_CONTROLLER_CONNECTION_H
