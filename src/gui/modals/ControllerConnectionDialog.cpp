/*
 * ControllerConnectionDialog.cpp - dialog allowing the user to create and
 *	modify links between controllers and models
 *
 * Copyright (c) 2008 Paul Giblock <drfaygo/at/gmail.com>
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

#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>

#include "AudioEngine.h"
#include "ControllerConnectionDialog.h"
#include "ControllerConnection.h"
#include "MidiController.h"
#include "MidiClient.h"
#include "MidiPortMenu.h"
#include "FontHelper.h"
#include "LcdSpinBox.h"
#include "LedCheckBox.h"
#include "Knob.h"
#include "ComboBox.h"
#include "GroupBox.h"
#include "Song.h"
#include "TabWidget.h"
#include "ToolButton.h"

#include "embed.h"


namespace lmms
{

class AutoDetectMidiController : public MidiController
{
public:
	AutoDetectMidiController( Model* parent ) :
		MidiController( parent ),
		m_detectedMidiChannel( 0 ),
		m_detectedMidiController(NONE)
	{
		updateName();
	}


	~AutoDetectMidiController() override = default;


	void processInEvent( const MidiEvent& event, const TimePos& time, f_cnt_t offset = 0 ) override
	{
		if( event.type() == MidiControlChange &&
			( m_midiPort.inputChannel() == 0 || m_midiPort.inputChannel() == event.channel() + 1 ) )
		{
			m_detectedMidiChannel = event.channel() + 1;
			m_detectedMidiController = event.controllerNumber();
			m_detectedMidiPort = Engine::audioEngine()->midiClient()->sourcePortName( event );

			emit valueChanged();
		}
	}


	// Would be a nice copy ctor, but too hard to add copy ctor because
	// model has none.
	MidiController* copyToMidiController( Model* parent )
	{
		auto c = new MidiController(parent);
		c->m_midiPort.setInputChannel( m_midiPort.inputChannel() );
		c->m_midiPort.setInputController( m_midiPort.inputController() );
		c->subscribeReadablePorts( m_midiPort.readablePorts() );
		c->updateName();

		return c;
	}


	void useDetected()
	{
		m_midiPort.setInputChannel( m_detectedMidiChannel );
		m_midiPort.setInputController( m_detectedMidiController );

		const MidiPort::Map& map = m_midiPort.readablePorts();
		for( MidiPort::Map::ConstIterator it = map.begin(); it != map.end(); ++it )
		{
			m_midiPort.subscribeReadablePort( it.key(),
									m_detectedMidiPort.isEmpty() || ( it.key() == m_detectedMidiPort ) );
		}
	}


public slots:
	void reset()
	{
		m_midiPort.setInputChannel( 0 );
		m_midiPort.setInputController( 0 );
	}


private:
	int m_detectedMidiChannel;
	int m_detectedMidiController;
	QString m_detectedMidiPort;

} ;



namespace gui
{

ControllerConnectionDialog::ControllerConnectionDialog( QWidget * _parent,
		const AutomatableModel * _target_model ) :
	QDialog( _parent ),
	m_readablePorts( nullptr ),
	m_midiAutoDetect( false ),
	m_modAmountModel( 1.0f, 0.0f, 4.0f, 0.01f, nullptr, tr( "Modulation amount" ) ),
	m_modPhaseModel( 0.0f, 0.0f, 360.0f, 1.0f, nullptr, tr( "Modulation phase" ) ),
	m_modSpeedModel( 1.0f, 0.01f, 16.0f, 0.01f, nullptr, tr( "Modulation speed" ) ),
	m_modBaseModel( 0.0f, -1.0f, 1.0f, 0.01f, nullptr, tr( "Modulation base offset" ) ),
	m_modInvertModel( false, nullptr, tr( "Modulation invert" ) ),
	m_amountModel( &m_modAmountModel ),
	m_phaseModel( &m_modPhaseModel ),
	m_speedModel( &m_modSpeedModel ),
	m_baseModel( &m_modBaseModel ),
	m_controller( nullptr ),
	m_targetModel( _target_model ),
	m_midiController( nullptr )
{
	setWindowIcon( embed::getIconPixmap( "setup_audio" ) );
	setWindowTitle( tr( "Connection Settings" ) );
	setModal( true );

	// Midi stuff
	m_midiGroupBox = new GroupBox( tr( "MIDI CONTROLLER" ), this );
	m_midiGroupBox->setGeometry( 8, 10, 240, 80 );
	connect( m_midiGroupBox->model(), SIGNAL(dataChanged()),
			this, SLOT(midiToggled()));
	
	m_midiChannelSpinBox = new LcdSpinBox( 2, m_midiGroupBox,
			tr( "Input channel" ) );
	m_midiChannelSpinBox->addTextForValue( 0, "--" );
	m_midiChannelSpinBox->setLabel( tr( "CHANNEL" ) );
	m_midiChannelSpinBox->move( 8, 24 );

	m_midiControllerSpinBox = new LcdSpinBox( 3, m_midiGroupBox,
			tr( "Input controller" ) );
	m_midiControllerSpinBox->addTextForValue(MidiController::NONE, "---" );
	m_midiControllerSpinBox->setLabel( tr( "CONTROLLER" ) );
	m_midiControllerSpinBox->move( 68, 24 );
	

	m_midiAutoDetectCheckBox =
			new LedCheckBox( tr("Auto Detect"),
				m_midiGroupBox, tr("Auto Detect") );
	m_midiAutoDetectCheckBox->setModel( &m_midiAutoDetect );
	m_midiAutoDetectCheckBox->move( 8, 60 );
	connect( &m_midiAutoDetect, SIGNAL(dataChanged()),
			this, SLOT(autoDetectToggled()));

	// when using with non-raw-clients we can provide buttons showing
	// our port-menus when being clicked
	if( !Engine::audioEngine()->midiClient()->isRaw() )
	{
		m_readablePorts = new MidiPortMenu( MidiPort::Mode::Input );
		connect( m_readablePorts, SIGNAL(triggered(QAction*)),
				this, SLOT(enableAutoDetect(QAction*)));
		auto rp_btn = new ToolButton(m_midiGroupBox);
		rp_btn->setText( tr( "MIDI-devices to receive "
						"MIDI-events from" ) );
		rp_btn->setIcon( embed::getIconPixmap( "piano" ) );
		rp_btn->setGeometry( 160, 24, 32, 32 );
		rp_btn->setMenu( m_readablePorts );
		rp_btn->setPopupMode( QToolButton::InstantPopup );
	}


	// User stuff
	m_userGroupBox = new GroupBox( tr( "USER CONTROLLER" ), this );
	m_userGroupBox->setGeometry( 8, 100, 240, 60 );
	connect( m_userGroupBox->model(), SIGNAL(dataChanged()),
			this, SLOT(userToggled()));

	m_userController = new ComboBox( m_userGroupBox, "Controller" );
	m_userController->setGeometry( 10, 24, 200, ComboBox::DEFAULT_HEIGHT );
	for (Controller * c : Engine::getSong()->controllers())
	{
		m_userController->model()->addItem( c->name() );
	}
	connect( m_userController->model(), SIGNAL(dataUnchanged()),
			this, SLOT(userSelected()));
	connect( m_userController->model(), SIGNAL(dataChanged()),
			this, SLOT(userSelected()));


	// Mapping functions
	m_mappingBox = new TabWidget( tr( "MAPPING FUNCTION" ), this );
	m_mappingBox->setGeometry( 8, 170, 240, 64 );
	m_mappingFunction = new QLineEdit( m_mappingBox );
	m_mappingFunction->setGeometry( 10, 20, 170, 16 );
	m_mappingFunction->setText( "input" );
	m_mappingFunction->setReadOnly( true );


	// Modulation shaping (per-target amount / phase / speed / base / invert)
	m_modGroupBox = new GroupBox( tr( "MODULATION" ), this );
	m_modGroupBox->setGeometry( 8, 236, 240, 168 );

	m_modAmountKnob = new Knob( KnobType::Bright26, tr( "AMNT" ), SMALL_FONT_SIZE, m_modGroupBox );
	m_modAmountKnob->setModel( &m_modAmountModel );
	m_modAmountKnob->setGeometry( 14, 20, 60, 64 );
	m_modAmountKnob->setHintText( tr( "Modulation amount:" ), " %" );

	m_modPhaseKnob = new Knob( KnobType::Bright26, tr( "PHS" ), SMALL_FONT_SIZE, m_modGroupBox );
	m_modPhaseKnob->setModel( &m_modPhaseModel );
	m_modPhaseKnob->setGeometry( 80, 20, 60, 64 );
	m_modPhaseKnob->setHintText( tr( "Phase offset:" ), " deg" );

	m_modSpeedKnob = new Knob( KnobType::Bright26, tr( "SPD" ), SMALL_FONT_SIZE, m_modGroupBox );
	m_modSpeedKnob->setModel( &m_modSpeedModel );
	m_modSpeedKnob->setGeometry( 146, 20, 60, 64 );
	m_modSpeedKnob->setHintText( tr( "Modulation speed multiplier:" ), "x" );

	m_modBaseKnob = new Knob( KnobType::Bright26, tr( "BASE" ), SMALL_FONT_SIZE, m_modGroupBox );
	m_modBaseKnob->setModel( &m_modBaseModel );
	m_modBaseKnob->setGeometry( 14, 90, 60, 64 );
	m_modBaseKnob->setHintText( tr( "Base offset (shifts range up/down):" ), "" );

	m_modInvertCheckBox = new LedCheckBox( tr( "Invert" ), m_modGroupBox,
										   tr( "Invert modulation direction" ) );
	m_modInvertCheckBox->setModel( &m_modInvertModel );
	m_modInvertCheckBox->setGeometry( 84, 118, 90, 20 );

	// Live preview: push shaping changes into the existing connection
	// immediately so the effect is audible while the dialog is open.
	connect( &m_modAmountModel, &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );
	connect( &m_modPhaseModel, &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );
	connect( &m_modSpeedModel, &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );
	connect( &m_modBaseModel, &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );
	connect( &m_modInvertModel, &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );
	connect( m_modGroupBox->model(), &Model::dataChanged, this, &ControllerConnectionDialog::applyModulationLive );

	// Buttons
	auto buttons = new QWidget(this);
	buttons->setGeometry( 8, 414, 240, 32 );

	auto btn_layout = new QHBoxLayout(buttons);
	btn_layout->setSpacing( 0 );
	btn_layout->setContentsMargins(0, 0, 0, 0);

	auto select_btn = new QPushButton(embed::getIconPixmap("add"), tr("OK"), buttons);
	connect( select_btn, SIGNAL(clicked()), 
				this, SLOT(selectController()));

	auto cancel_btn = new QPushButton(embed::getIconPixmap("cancel"), tr("Cancel"), buttons);
	connect( cancel_btn, SIGNAL(clicked()),
				this, SLOT(reject()));

	btn_layout->addStretch();
	btn_layout->addSpacing( 10 );
	btn_layout->addWidget( select_btn );
	btn_layout->addSpacing( 10 );
	btn_layout->addWidget( cancel_btn );
	btn_layout->addSpacing( 10 );

	setFixedSize( 256, 456 );

	// Crazy MIDI View stuff

	// TODO, handle by making this a model for the Dialog "view"
	ControllerConnection * cc = m_targetModel ? m_targetModel->controllerConnection() : nullptr;

	// Snapshot the pre-dialog connection state FIRST, before any widget model
	// writes below can push placeholder values into the live connection. The
	// snapshot is used by done() to restore everything on Cancel.
	if( m_targetModel )
	{
		m_hadConnection = ( cc != nullptr );
		if( cc )
		{
			m_origController = cc->getController();
			m_origModAmount = cc->modAmount();
			m_origModPhase = cc->modPhase();
			m_origModSpeed = cc->modSpeed();
			m_origModBase = cc->modBase();
			m_origModInvert = cc->modInvert();
			m_origModEnabled = cc->modEnabled();
		}
	}

	// Prefill per-target modulation shaping from the existing connection
	// BEFORE selecting the controller: selecting it triggers userSelected(),
	// whose live-apply would otherwise push the still-default knob values into
	// the connection and wipe the stored shaping.
	if( cc )
	{
		m_modAmountModel.setValue( cc->modAmount() );
		m_modPhaseModel.setValue( cc->modPhase() );
		m_modSpeedModel.setValue( cc->modSpeed() );
		m_modBaseModel.setValue( cc->modBase() );
		m_modInvertModel.setValue( cc->modInvert() );
		m_modGroupBox->model()->setValue( cc->modEnabled() );
	}
	else
	{
		m_modGroupBox->model()->setValue( true );
	}

	// Select the connection's controller exactly once. m_initializing keeps
	// applyUserSelection()/liveUpdate() from mutating the connection while we
	// are still filling the widgets.
	if( cc && cc->getController()->type() != Controller::ControllerType::Dummy && Engine::getSong() )
	{
		if ( cc->getController()->type() == Controller::ControllerType::Midi )
		{
			m_midiGroupBox->model()->setValue( true );
			// ensure controller is created
			midiToggled();

			auto cont = (MidiController*)(cc->getController());
			m_midiChannelSpinBox->model()->setValue( cont->m_midiPort.inputChannel() );
			m_midiControllerSpinBox->model()->setValue( cont->m_midiPort.inputController() );

			m_midiController->subscribeReadablePorts( static_cast<MidiController*>( cc->getController() )->m_midiPort.readablePorts() );
		}
		else
		{
			auto& controllers = Engine::getSong()->controllers();
			auto it = std::find(controllers.begin(), controllers.end(), cc->getController());

			if (it != controllers.end())
			{
				int idx = std::distance(controllers.begin(), it);
				m_userGroupBox->model()->setValue( true );
				m_userController->model()->setValue( idx );
			}
		}
	}
	else if( !cc )
	{
		m_midiGroupBox->model()->setValue( true );
	}

	m_initializing = false;
	updateModulationEnabled();

	// Bind the shaping knobs to the connection's persistent models so that a
	// controller attached to them is stored with the connection and restored
	// with the project (nested modulation).
	if( cc )
	{
		auto snapshotController = []( FloatModel* m ) -> Controller* {
			ControllerConnection* c = m->controllerConnection();
			if( c == nullptr ) { return nullptr; }
			Controller* ctrl = c->getController();
			return ctrl != nullptr && ctrl->type() != Controller::ControllerType::Dummy ? ctrl : nullptr;
		};
		m_origAmountController = snapshotController( cc->modAmountModel() );
		m_origPhaseController = snapshotController( cc->modPhaseModel() );
		m_origSpeedController = snapshotController( cc->modSpeedModel() );
		m_origBaseController = snapshotController( cc->modBaseModel() );
		bindToConnection( cc, false );
	}

	show();
}




ControllerConnectionDialog::~ControllerConnectionDialog()
{
	delete m_readablePorts;

	delete m_midiController;
}




bool ControllerConnectionDialog::modEnabled() const
{
	return m_modGroupBox->model()->value();
}




void ControllerConnectionDialog::selectController()
{
	// Midi
	if (m_midiGroupBox->model()->value())
	{
		if( m_midiControllerSpinBox->model()->value() > 0 )
		{
			auto mc = m_midiController->copyToMidiController(Engine::getSong());

			/*
			if( m_targetModel->getTrack() && 
					!m_targetModel->getTrack()->displayName().isEmpty() )
			{
				mc->m_midiPort.setName( QString( "%1 (%2)" ).
						arg( m_targetModel->getTrack()->displayName() ).
						arg( m_targetModel->displayName() ) );
			}
			else
			{
				mc->m_midiPort.setName( m_targetModel->displayName() );
			}
			*/
			mc->m_midiPort.setName( m_targetModel->fullDisplayName() );
			m_controller = mc;
		}
	}
	// User
	else 
	{
		if (m_userGroupBox->model()->value() && Engine::getSong()->controllers().size())
		{
			m_controller = Engine::getSong()->controllers().at( 
					m_userController->model()->value() );
		}

		if( m_controller && m_controller->hasModel( m_targetModel ) )
		{
			QMessageBox::warning(this, tr("LMMS"), tr("Cycle Detected."));
			return;
		}
	
	}

	accept();
}




void ControllerConnectionDialog::midiToggled()
{
	int enabled = m_midiGroupBox->model()->value();
	if( enabled != 0 )
	{
		if( m_userGroupBox->model()->value() != 0 )
		{
			m_userGroupBox->model()->setValue( 0 );
		}

		if( !m_midiController )
		{
			m_midiController = new AutoDetectMidiController( Engine::getSong() );

			MidiPort::Map map = m_midiController->m_midiPort.readablePorts();
			for( MidiPort::Map::Iterator it = map.begin(); it != map.end(); ++it )
			{
				it.value() = true;
			}
			m_midiController->subscribeReadablePorts( map );

			m_midiChannelSpinBox->setModel( &m_midiController->m_midiPort.m_inputChannelModel );
			m_midiControllerSpinBox->setModel( &m_midiController->m_midiPort.m_inputControllerModel );

			if( m_readablePorts )
			{
				m_readablePorts->setModel( &m_midiController->m_midiPort );
			}

			connect( m_midiController, SIGNAL(valueChanged()), this, SLOT(midiValueChanged()));
		}
	}
	m_midiAutoDetect.setValue( enabled );
	updateModulationEnabled();

	m_midiChannelSpinBox->setEnabled( enabled );
	m_midiControllerSpinBox->setEnabled( enabled );
	m_midiAutoDetectCheckBox->setEnabled( enabled );
}




void ControllerConnectionDialog::userToggled()
{
	int enabled = m_userGroupBox->model()->value();
	if( enabled != 0 && m_midiGroupBox->model()->value() != 0 )
	{
		m_midiGroupBox->model()->setValue( 0 );
	}
}




void ControllerConnectionDialog::userSelected()
{
	m_userGroupBox->model()->setValue( 1 );
	userToggled();
	updateModulationEnabled();
	applyUserSelection();
}




// Apply the picked user controller to the target model immediately so the
// link is audible without pressing OK. Cancel restores the snapshot taken
// in the constructor (see done()).
void ControllerConnectionDialog::applyUserSelection()
{
	// The constructor fills the widgets from the stored connection; those
	// writes must not be treated as user edits.
	if( m_initializing ) { return; }

	if( !m_userGroupBox->model()->value() || !m_targetModel || !Engine::getSong() )
	{
		return;
	}

	auto& controllers = Engine::getSong()->controllers();
	const int idx = m_userController->model()->value();
	if( controllers.empty() || idx < 0 || idx >= static_cast<int>( controllers.size() ) )
	{
		return;
	}

	Controller * c = controllers[idx];
	if( !c ) { return; }

	ControllerConnection * cc = m_targetModel->controllerConnection();

	// Re-selecting the already linked controller is always fine; a different
	// one needs the usual cycle check.
	if( !( cc && cc->getController() == c ) && c->hasModel( m_targetModel ) )
	{
		QMessageBox::warning( this, tr("LMMS"), tr("Cycle Detected.") );
		return;
	}

	auto* model = const_cast<AutomatableModel*>( m_targetModel );

	if( cc )
	{
		const bool sameController = ( cc->getController() == c );
		cc->setController( c );
		// Re-selecting the already linked controller (e.g. when reopening the
		// dialog via "Edit connection") must not reset the per-target
		// modulation shaping stored on the connection.
		if( !sameController )
		{
			cc->setModulation( m_amountModel->value(), m_phaseModel->value(),
					m_speedModel->value(), m_modInvertModel.value(),
					m_baseModel->value() );
		}
	}
	else
	{
		cc = new ControllerConnection( c );
		model->setControllerConnection( cc );
		cc->setModulation( m_amountModel->value(), m_phaseModel->value(),
				m_speedModel->value(), m_modInvertModel.value(),
				m_baseModel->value() );
	}

	// From now on the shaping knobs edit the connection's own models, so a
	// controller attached to them is persisted with the connection.
	bindToConnection( cc, true );

	if( cc )
	{
		cc->setModulationEnabled( m_modGroupBox->model()->value() );
	}

	m_liveApplied = true;
}




void ControllerConnectionDialog::applyModulationLive()
{
	// never apply during construction: the models are filled one by
	// one and each intermediate state still holds defaults for the
	// rest, which would overwrite the connection's stored shaping
	if( m_initializing ) { return; }
	ControllerConnection* cc = m_targetModel ? m_targetModel->controllerConnection() : nullptr;
	if( cc == nullptr ) { return; }
	cc->setModulationEnabled( m_modGroupBox->model()->value() );
	if( m_amountModel == cc->modAmountModel() )
	{
		// The knobs already edit the connection's models; only the plain
		// invert flag has to be pushed.
		cc->setModulationInvert( m_modInvertModel.value() );
	}
	else
	{
		cc->setModulation( m_amountModel->value(), m_phaseModel->value(),
				m_speedModel->value(), m_modInvertModel.value(),
				m_baseModel->value() );
	}
}




void ControllerConnectionDialog::bindToConnection( ControllerConnection* cc, bool transferFromLocal )
{
	if( cc == nullptr || m_amountModel == cc->modAmountModel() ) { return; }

	auto bind = [transferFromLocal]( FloatModel*& current, FloatModel* local,
		FloatModel* target, Knob* knob )
	{
		if( transferFromLocal )
		{
			if( local->controllerConnection() && target->controllerConnection() == nullptr )
			{
				// Move a controller the user attached to the dialog-local knob
				// onto the persistent model.
				ControllerConnection* c = local->controllerConnection();
				local->setControllerConnection( nullptr );
				target->setControllerConnection( c );
			}
			else
			{
				target->setValue( local->value() );
			}
		}
		else
		{
			local->setValue( target->value() );
		}
		current = target;
		knob->setModel( target );
	};

	bind( m_amountModel, &m_modAmountModel, cc->modAmountModel(), m_modAmountKnob );
	bind( m_phaseModel, &m_modPhaseModel, cc->modPhaseModel(), m_modPhaseKnob );
	bind( m_speedModel, &m_modSpeedModel, cc->modSpeedModel(), m_modSpeedKnob );
	bind( m_baseModel, &m_modBaseModel, cc->modBaseModel(), m_modBaseKnob );
}




void ControllerConnectionDialog::unbindFromConnection( ControllerConnection* cc )
{
	if( cc == nullptr || m_amountModel != cc->modAmountModel() ) { return; }

	auto unbind = []( FloatModel*& current, FloatModel* local,
		FloatModel* target, Knob* knob )
	{
		if( current != target ) { return; }
		local->setValue( target->value() );
		if( target->controllerConnection() && local->controllerConnection() == nullptr )
		{
			// Keep a controller attached to the model alive after the
			// connection is deleted.
			ControllerConnection* c = target->controllerConnection();
			target->setControllerConnection( nullptr );
			local->setControllerConnection( c );
		}
		current = local;
		knob->setModel( local );
	};

	unbind( m_amountModel, &m_modAmountModel, cc->modAmountModel(), m_modAmountKnob );
	unbind( m_phaseModel, &m_modPhaseModel, cc->modPhaseModel(), m_modPhaseKnob );
	unbind( m_speedModel, &m_modSpeedModel, cc->modSpeedModel(), m_modSpeedKnob );
	unbind( m_baseModel, &m_modBaseModel, cc->modBaseModel(), m_modBaseKnob );
}




void ControllerConnectionDialog::done( int r )
{
	auto* model = m_targetModel ? const_cast<AutomatableModel*>( m_targetModel ) : nullptr;
	ControllerConnection* cc = model ? model->controllerConnection() : nullptr;

	if( r == QDialog::Rejected )
	{
		// Restore controllers attached to the shaping models while the dialog
		// was open, then the shaping parameters themselves.
		if( cc )
		{
			auto restoreController = []( FloatModel* m, Controller* orig ) {
				ControllerConnection* cur = m->controllerConnection();
				if( cur == nullptr ) { return; }
				Controller* curController = cur->getController();
				if( curController == orig ) { return; }
				if( orig != nullptr ) { cur->setController( orig ); }
				else { delete cur; }
			};
			restoreController( cc->modAmountModel(), m_origAmountController );
			restoreController( cc->modPhaseModel(), m_origPhaseController );
			restoreController( cc->modSpeedModel(), m_origSpeedController );
			restoreController( cc->modBaseModel(), m_origBaseController );

			if( m_hadConnection )
			{
				cc->setController( m_origController );
			}
			cc->setModulation( m_origModAmount, m_origModPhase,
					m_origModSpeed, m_origModInvert, m_origModBase );
			cc->setModulationEnabled( m_origModEnabled );
		}
	}

	if( r == QDialog::Rejected && m_liveApplied && model )
	{
		if( m_hadConnection )
		{
			if( cc == nullptr && m_origController )
			{
				cc = new ControllerConnection( m_origController );
				cc->setModulation( m_origModAmount, m_origModPhase,
						m_origModSpeed, m_origModInvert, m_origModBase );
				cc->setModulationEnabled( m_origModEnabled );
				model->setControllerConnection( cc );
			}
		}
		else if( cc )
		{
			// Route the knobs back to the local models before deleting the
			// connection they are bound to.
			unbindFromConnection( cc );
			delete cc;
			model->setControllerConnection( nullptr );
		}
	}

	QDialog::done( r );
}




void ControllerConnectionDialog::updateModulationEnabled()
{
	// Phase and speed shaping only make sense for periodic controllers
	// (e.g. LFO); they are disabled for MIDI and other event sources.
	Controller * sel = nullptr;
	if( m_midiGroupBox->model()->value() )
	{
		sel = nullptr; // MIDI controllers are not periodic
	}
	else if( m_userGroupBox->model()->value() && Engine::getSong() &&
		!Engine::getSong()->controllers().empty() )
	{
		const int idx = m_userController->model()->value();
		const auto & ctrls = Engine::getSong()->controllers();
		if( idx >= 0 && idx < static_cast<int>( ctrls.size() ) )
		{
			sel = ctrls[idx];
		}
	}
	else if( m_targetModel && m_targetModel->controllerConnection() &&
			 m_targetModel->controllerConnection()->getController() )
	{
		sel = m_targetModel->controllerConnection()->getController();
	}

	const bool periodic = sel && sel->supportsPhaseModulation();
	m_modPhaseKnob->setEnabled( periodic );
	m_modSpeedKnob->setEnabled( periodic );
}




void ControllerConnectionDialog::autoDetectToggled()
{
	if (m_midiAutoDetect.value() && m_midiController)
	{
		m_midiController->reset();
	}
}




void ControllerConnectionDialog::midiValueChanged()
{
	if( m_midiAutoDetect.value() )
	{
		m_midiController->useDetected();
		if( m_readablePorts )
		{
			m_readablePorts->updateMenu();
		}
	}
}



void ControllerConnectionDialog::enableAutoDetect( QAction * _a )
{
	if( _a->isChecked() )
	{
		m_midiAutoDetectCheckBox->model()->setValue( true );
	}
}



} // namespace gui

} // namespace lmms
