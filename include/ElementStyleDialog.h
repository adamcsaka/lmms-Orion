/*
 * ElementStyleDialog.h - per-element color/texture override editor
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef LMMS_GUI_ELEMENT_STYLE_DIALOG_H
#define LMMS_GUI_ELEMENT_STYLE_DIALOG_H

#include <QDialog>

#include "ThemeManager.h"

class QComboBox;
class QLabel;
class QSlider;
class QPushButton;

namespace lmms::gui
{

// Lets the user override one UI element group's background: an optional
// color (with alpha) and/or a procedurally generated texture tile.
class ElementStyleDialog : public QDialog
{
	Q_OBJECT
public:
	ElementStyleDialog(const QString& elementKey, const QString& title,
			const ElementStyle& current, QWidget* parent = nullptr);

	const ElementStyle& result() const { return m_result; }

private slots:
	void pickElementColor();
	void pickTexColor1();
	void pickTexColor2();
	void updatePreview();

private:
	QImage generateTexture() const;

	QString m_key;
	ElementStyle m_result;
	QColor m_color;      // element color (invalid = none)
	QColor m_texColor1;
	QColor m_texColor2;

	QPushButton* m_colorBtn = nullptr;
	QPushButton* m_texColor1Btn = nullptr;
	QPushButton* m_texColor2Btn = nullptr;
	QComboBox* m_texTypeCombo = nullptr;
	QSlider* m_opacitySlider = nullptr;
	QLabel* m_opacityLabel = nullptr;
	QLabel* m_preview = nullptr;
};

} // namespace lmms::gui

#endif // LMMS_GUI_ELEMENT_STYLE_DIALOG_H
