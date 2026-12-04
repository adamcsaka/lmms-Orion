/*
 * EffectSelectDialog.cpp - dialog to choose effect plugin
 *
 * Copyright (c) 2006-2009 Tobias Doerffel <tobydox/at/users.sourceforge.net>
 * Copyright (c) 2023 Lost Robot <r94231/at/gmail.com>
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

#include "EffectSelectDialog.h"
#include "DummyEffect.h"
#include "EffectChain.h"
#include "embed.h"
#include "PluginFactory.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTableView>
#include <QVBoxLayout>


namespace lmms::gui
{

EffectSelectDialog::EffectSelectDialog(QWidget* parent, const QStringList& excludedPluginPrefixes) :
	QDialog(parent),
	m_effectEntries(),
	m_currentEntry(),
	m_sourceModel(),
	m_model(),
	m_descriptionWidget(nullptr),
	m_pluginList(new QTableView(this)),
	m_scrollArea(new QScrollArea(this))
{
	setWindowTitle(tr("Add effect"));
	resize(640, 480);
	
	setWindowIcon(embed::getIconPixmap("setup_audio"));

	// Query effects from cached plugin metadata (no DLLs loaded yet)
	const auto isExcluded = [&excludedPluginPrefixes](const QString& pluginName) {
		for (const auto& prefix : excludedPluginPrefixes)
		{
			if (pluginName.startsWith(prefix, Qt::CaseInsensitive)) { return true; }
		}
		return false;
	};
	for (const auto& info : getPluginFactory()->pluginInfos())
	{
		if (info.type != Plugin::Type::Effect)
		{
			continue;
		}
		if (isExcluded(info.name()))
		{
			continue;
		}
		if (info.hasSubPluginFeatures)
		{
			for (const auto& sub : info.subPlugins)
			{
				EffectSelectEntry entry;
				entry.pluginName = info.name();
				entry.keyName = sub.name;
				entry.displayName = sub.displayName;
				entry.typeName = info.displayName;
				entry.description = sub.description;
				entry.author = info.author;
				entry.logoFile = !sub.logoFile.isEmpty() ? sub.logoFile : info.logoFile;
				entry.hasSubPluginFeatures = true;
				entry.attributes = sub.attributes;
				m_effectEntries << entry;
			}
		}
		else
		{
			EffectSelectEntry entry;
			entry.pluginName = info.name();
			entry.keyName = info.internalName;
			entry.displayName = info.displayName;
			entry.typeName = "LMMS";
			entry.description = info.description;
			entry.author = info.author;
			entry.logoFile = info.logoFile;
			entry.hasSubPluginFeatures = false;
			m_effectEntries << entry;
		}
	}

	// Fill the source model
	m_sourceModel.setHorizontalHeaderItem(0, new QStandardItem(tr("Name")));
	m_sourceModel.setHorizontalHeaderItem(1, new QStandardItem(tr("Type")));
	int row = 0;
	for (const EffectSelectEntry& entry : m_effectEntries)
	{
		m_sourceModel.setItem(row, 0, new QStandardItem(entry.displayName));
		m_sourceModel.setItem(row, 1, new QStandardItem(entry.typeName));
		++row;
	}

	// Setup filtering
	m_model.setSourceModel(&m_sourceModel);
	m_model.setFilterCaseSensitivity(Qt::CaseInsensitive);

	QHBoxLayout* mainLayout = new QHBoxLayout(this);

	QVBoxLayout* leftSectionLayout = new QVBoxLayout();

	QStringList buttonLabels = { tr("All"), "LMMS", "LADSPA", "LV2", "VST" };
	QStringList buttonSearchString = { "", "LMMS", "LADSPA", "LV2", "VST" };

	for (int i = 0; i < buttonLabels.size(); ++i)
	{
		const QString& label = buttonLabels[i];
		const QString& searchString = buttonSearchString[i];

		QPushButton* button = new QPushButton(label, this);
		button->setFixedSize(50, 50);
		button->setFocusPolicy(Qt::NoFocus);
		leftSectionLayout->addWidget(button);

		connect(button, &QPushButton::clicked, this, [this, searchString] {
			m_model.setEffectTypeFilter(searchString);
			updateSelection();
		});
	}

	leftSectionLayout->addStretch();// Add stretch to the button layout to push buttons to the top
	mainLayout->addLayout(leftSectionLayout);

	m_filterEdit = new QLineEdit(this);
	connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
		m_model.setFilterRegularExpression(QRegularExpression(text, QRegularExpression::CaseInsensitiveOption));
	});
	connect(m_filterEdit, &QLineEdit::textChanged, this, &EffectSelectDialog::updateSelection);
	m_filterEdit->setFocus();
	m_filterEdit->setFocusPolicy(Qt::StrongFocus);
	m_filterEdit->setPlaceholderText(tr("Search"));
	m_filterEdit->setClearButtonEnabled(true);
	m_filterEdit->addAction(embed::getIconPixmap("zoom"), QLineEdit::LeadingPosition);

	m_pluginList->setModel(&m_model);
	m_pluginList->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_pluginList->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_pluginList->setSelectionMode(QAbstractItemView::SingleSelection);
	m_pluginList->setSortingEnabled(true);
	m_pluginList->sortByColumn(0, Qt::AscendingOrder);  // Initial sort by column 0 (Name)
	m_pluginList->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	m_pluginList->verticalHeader()->hide();
	m_pluginList->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_pluginList->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_pluginList->setFocusPolicy(Qt::NoFocus);

	// Scroll Area
	m_scrollArea->setWidgetResizable(true);
	QWidget* scrollAreaWidgetContents = new QWidget(m_scrollArea);
	scrollAreaWidgetContents->setObjectName("scrollAreaWidgetContents");
	m_scrollArea->setWidget(scrollAreaWidgetContents);
	m_scrollArea->setMaximumHeight(180);
	m_scrollArea->setFocusPolicy(Qt::NoFocus);

	// Button Box
	QDialogButtonBox* buttonBox = new QDialogButtonBox(Qt::Horizontal, this);
	buttonBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
	buttonBox->setFocusPolicy(Qt::NoFocus);
	connect(buttonBox, &QDialogButtonBox::accepted, this, &EffectSelectDialog::acceptSelection);
	connect(buttonBox, &QDialogButtonBox::rejected, this, &EffectSelectDialog::reject);

	QVBoxLayout* rightSectionLayout = new QVBoxLayout();
	rightSectionLayout->addWidget(m_filterEdit);
	rightSectionLayout->addWidget(m_pluginList);
	rightSectionLayout->addWidget(m_scrollArea);
	rightSectionLayout->addWidget(buttonBox);
	mainLayout->addLayout(rightSectionLayout);

	setLayout(mainLayout);

	auto selectionModel = new QItemSelectionModel(&m_model);
	m_pluginList->setSelectionModel(selectionModel);
	connect(selectionModel, &QItemSelectionModel::currentRowChanged,
			this, &EffectSelectDialog::rowChanged);

	connect(m_pluginList, &QTableView::doubleClicked,
			this, &EffectSelectDialog::acceptSelection);
	
	setModal(true);
	installEventFilter(this);

	updateSelection();
	show();
}


Effect* EffectSelectDialog::instantiateSelectedPlugin(EffectChain* parent)
{
	Effect* result = nullptr;
	if (!m_currentEntry.pluginName.isEmpty())
	{
		EffectKey key(nullptr, m_currentEntry.keyName, m_currentEntry.attributes);
		result = Effect::instantiate(m_currentEntry.pluginName, parent, &key);
	}
	if (!result)
	{
		result = new DummyEffect(parent, QDomElement());
	}
	return result;
}

void EffectSelectDialog::acceptSelection()
{
	if (!m_currentEntry.pluginName.isEmpty())
	{
		accept();
	}
}

void EffectSelectDialog::rowChanged(const QModelIndex& idx, const QModelIndex&)
{
	delete m_descriptionWidget;
	m_descriptionWidget = nullptr;

	const int sourceRow = m_model.mapToSource(idx).row();
	if (sourceRow < 0 || sourceRow >= m_effectEntries.size())
	{
		// Invalidate current selection
		m_currentEntry = EffectSelectEntry();
		return;
	}
	m_currentEntry = m_effectEntries[sourceRow];

	m_descriptionWidget = new QWidget;

	auto hbox = new QHBoxLayout(m_descriptionWidget);
	hbox->setAlignment(Qt::AlignTop);

	// Load the plugin on demand so the description pane can show the real
	// descriptor (e.g. sub-plugin port info). If loading fails, the cached
	// metadata is used as a fallback.
	const PluginFactory::PluginInfo pi =
		getPluginFactory()->pluginInfo(m_currentEntry.pluginName.toUtf8());
	const Plugin::Descriptor* desc = pi.descriptor;
	EffectKey key(desc, m_currentEntry.keyName, m_currentEntry.attributes);

	QPixmap logo;
	if (desc != nullptr)
	{
		if (const PixmapLoader* pixLoa = key.logo())
		{
			logo = pixLoa->pixmap();
		}
	}
	if (logo.isNull() && !m_currentEntry.logoFile.isEmpty())
	{
		logo = QPixmap(m_currentEntry.logoFile);
	}
	if (!logo.isNull())
	{
		auto logoLabel = new QLabel(m_descriptionWidget);
		logoLabel->setPixmap(logo);
		logoLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
		logoLabel->setMaximumSize(64, 64);

		hbox->addWidget(logoLabel);
	}

	auto textualInfoWidget = new QWidget(m_descriptionWidget);
	textualInfoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	hbox->addWidget(textualInfoWidget);

	auto textWidgetLayout = new QVBoxLayout(textualInfoWidget);
	textWidgetLayout->setContentsMargins(4, 4, 4, 4);
	textWidgetLayout->setSpacing(8);

	if (desc != nullptr && desc->subPluginFeatures != nullptr)
	{
		auto subWidget = new QWidget(textualInfoWidget);
		auto subLayout = new QVBoxLayout(subWidget);
		subLayout->setContentsMargins(0, 0, 0, 0);
		subLayout->setSpacing(8);

		desc->subPluginFeatures->fillDescriptionWidget(subWidget, &key);
		for (QWidget* w : subWidget->findChildren<QWidget*>())
		{
			if (w->parent() == subWidget)
			{
				subLayout->addWidget(w);
				subLayout->setAlignment(w, QFlags<Qt::AlignmentFlag>(Qt::AlignTop | Qt::AlignLeft));
			}
		}
		textWidgetLayout->addWidget(subWidget);
	}
	else
	{
		const QString displayName = desc != nullptr
			? QString::fromUtf8(desc->displayName) : m_currentEntry.displayName;
		QString author = desc != nullptr
			? QString::fromUtf8(desc->author) : m_currentEntry.author;
		const QString description = desc != nullptr
			? QString::fromUtf8(desc->description) : m_currentEntry.description;

		// HACK: Markup inside translation strings due to RTL not being handled correctly.
		// Move the markup out of the translation strings and into the QString template as soon as RTL layout works properly
		auto labelText = QString{
			"<p>%1%2</p>"
			"<p>%3%4</p>"
			"<p>%5%6</p>"
		}.arg(
			tr("<b>Name: </b>"), displayName,
			tr("<b>Author: </b>"), author
				.replace("/dot/", ".").replace("/at/", "@").toHtmlEscaped(),
			tr("<b>Description: </b>"), qApp->translate("PluginBrowser", description.toUtf8().constData())
				.toHtmlEscaped()
		);

		auto label = new QLabel(labelText, m_descriptionWidget);
		label->setWordWrap(true);
		textWidgetLayout->addWidget(label);
	}

	m_scrollArea->setWidget(m_descriptionWidget);
	m_descriptionWidget->show();
}

void EffectSelectDialog::updateSelection()
{
	// No valid selection anymore due to changed filter?
	if (m_pluginList->selectionModel()->selection().size() <= 0)
	{
		// Then select our first item
		m_pluginList->selectionModel()->
			select(m_model.index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		rowChanged(m_model.index(0, 0), QModelIndex());
	}
}

bool EffectSelectDialog::eventFilter(QObject *obj, QEvent *event)
{
	if (obj == this && event->type() == QEvent::KeyPress)
	{
		QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
		if (keyEvent->key() == Qt::Key_Up || keyEvent->key() == Qt::Key_Down)
		{
			QItemSelectionModel* selectionModel = m_pluginList->selectionModel();
			int currentRow = selectionModel->currentIndex().row();
			int newRow = (keyEvent->key() == Qt::Key_Up) ? currentRow - 1 : currentRow + 1;
			int rowCount = m_pluginList->model()->rowCount();
			newRow = qBound(0, newRow, rowCount - 1);
			
			selectionModel->setCurrentIndex(m_pluginList->model()->index(newRow, 0),
				QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
			m_pluginList->scrollTo(m_pluginList->model()->index(newRow, 0));
			return true;
		}
	}

	return QDialog::eventFilter(obj, event);
}

} // namespace lmms::gui
