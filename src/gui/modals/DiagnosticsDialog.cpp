/*
 * DiagnosticsDialog.cpp - build information and recent warnings/errors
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

#include "DiagnosticsDialog.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSysInfo>
#include <QVBoxLayout>

#include "AppLog.h"
#include "lmmsversion.h"

namespace lmms::gui
{

DiagnosticsDialog::DiagnosticsDialog( QWidget* parent ) :
	QDialog( parent )
{
	setWindowTitle( tr( "Diagnostics" ) );
	setMinimumSize( 660, 440 );

	auto* layout = new QVBoxLayout( this );

	auto* info = new QLabel( tr( "LMMS %1 · Qt %2 · %3" )
		.arg( QLatin1String( LMMS_VERSION ), QLatin1String( qVersion() ),
			QSysInfo::prettyProductName() ), this );
	layout->addWidget( info );

	m_text = new QPlainTextEdit( this );
	m_text->setReadOnly( true );
	m_text->setLineWrapMode( QPlainTextEdit::NoWrap );
	layout->addWidget( m_text, 1 );

	auto* buttons = new QHBoxLayout;
	auto* refreshBtn = new QPushButton( tr( "Refresh" ), this );
	connect( refreshBtn, &QPushButton::clicked, this, &DiagnosticsDialog::refresh );
	buttons->addWidget( refreshBtn );
	auto* copyBtn = new QPushButton( tr( "Copy to clipboard" ), this );
	connect( copyBtn, &QPushButton::clicked, this, &DiagnosticsDialog::copyToClipboard );
	buttons->addWidget( copyBtn );
	auto* clearBtn = new QPushButton( tr( "Clear log" ), this );
	connect( clearBtn, &QPushButton::clicked, this, &DiagnosticsDialog::clearLog );
	buttons->addWidget( clearBtn );
	buttons->addStretch( 1 );
	auto* box = new QDialogButtonBox( QDialogButtonBox::Close, this );
	connect( box, &QDialogButtonBox::rejected, this, &QDialog::reject );
	buttons->addWidget( box );
	layout->addLayout( buttons );

	refresh();
}


QString DiagnosticsDialog::buildReport() const
{
	QString report;
	report += tr( "LMMS: %1" ).arg( QLatin1String( LMMS_VERSION ) ) + QLatin1Char( '\n' );
	report += tr( "Qt: %1" ).arg( QLatin1String( qVersion() ) ) + QLatin1Char( '\n' );
	report += tr( "Platform: %1" ).arg( QSysInfo::prettyProductName() ) + QLatin1Char( '\n' );
	report += tr( "CPU architecture: %1" ).arg( QSysInfo::currentCpuArchitecture() ) + QLatin1Char( '\n' );
	report += QStringLiteral( "\n" );

	const QStringList messages = appLog().messages();
	report += tr( "Recent warnings and errors (%1):" ).arg( messages.size() ) + QLatin1Char( '\n' );
	if( messages.isEmpty() )
	{
		report += tr( "(none)" ) + QLatin1Char( '\n' );
	}
	else
	{
		for( const QString& message : messages )
		{
			report += message + QLatin1Char( '\n' );
		}
	}
	return report;
}


void DiagnosticsDialog::refresh()
{
	m_text->setPlainText( buildReport() );
}


void DiagnosticsDialog::copyToClipboard()
{
	QGuiApplication::clipboard()->setText( buildReport() );
}


void DiagnosticsDialog::clearLog()
{
	appLog().clear();
	refresh();
}

} // namespace lmms::gui
