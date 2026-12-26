/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2013  Nick Tiskov <daymansmail@gmail.com>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "autoexpandabledialog.h"

#include <QString>

#include "base/path.h"
#include "ui_autoexpandabledialog.h"

AutoExpandableDialog::AutoExpandableDialog(QWidget *parent, const QString &title, const QString &label
        , ResultHandler onAccept, const bool excludeExtension)
    : QDialog(parent)
    , m_onAccept {std::move(onAccept)}
    , m_excludeExtension {excludeExtension}
    , m_ui {new Ui::AutoExpandableDialog}
{
    m_ui->setupUi(this);

    setWindowTitle(title);
    m_ui->textLabel->setText(label);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, [this]
    {
        if (m_onAccept(text()))
        {
            QDialog::accept();
            return;
        }

        focusText();
    });
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

AutoExpandableDialog::~AutoExpandableDialog()
{
    delete m_ui;
}

QString AutoExpandableDialog::text() const
{
    return m_ui->textEdit->text();
}

void AutoExpandableDialog::setText(const QString &text)
{
    m_ui->textEdit->setText(text);
    focusText();
}

void AutoExpandableDialog::setEchoMode(const QLineEdit::EchoMode mode)
{
    m_ui->textEdit->setEchoMode(mode);
}

void AutoExpandableDialog::setInputMethodHints(const Qt::InputMethodHints hints)
{
    m_ui->textEdit->setInputMethodHints(hints);
}

bool AutoExpandableDialog::defaultResultHandler(const QString &)
{
    return true;
}

QString AutoExpandableDialog::getText(QWidget *parent, const QString &title, const QString &label
    , const QLineEdit::EchoMode mode, const QString &text
    , bool *ok, const bool excludeExtension, const Qt::InputMethodHints inputMethodHints)
{
    AutoExpandableDialog dialog {parent, title, label, &defaultResultHandler, excludeExtension};
    dialog.setEchoMode(mode);
    dialog.setInputMethodHints(inputMethodHints);
    dialog.setText(text);

    const bool result = dialog.exec();
    if (ok)
        *ok = result;

    return result ? dialog.text() : QString();
}

void AutoExpandableDialog::showEvent(QShowEvent *e)
{
    // Overriding showEvent is required for consistent UI with fixed size under custom DPI
    QDialog::showEvent(e);

    // Show dialog and resize textbox to fit the text
    // NOTE: For unknown reason QFontMetrics gets more accurate when called from showEvent.
    int wd = m_ui->textEdit->fontMetrics().horizontalAdvance(text()) + 4;

    if (!windowTitle().isEmpty())
    {
        // not really the font metrics in window title, so we enlarge it a bit,
        // including the small icon and close button width
        const int w = fontMetrics().horizontalAdvance(windowTitle()) * 1.8;
        wd = std::max(wd, w);
    }

    if (!m_ui->textLabel->text().isEmpty())
    {
        const int w = m_ui->textLabel->fontMetrics().horizontalAdvance(m_ui->textLabel->text());
        wd = std::max(wd, w);
    }

    // Now resize the dialog to fit the contents
    // max width of text from either of: label, title, textedit
    // If the value is less than dialog default size, default size is used
    if (wd > width())
    {
        const QSize size {(width() - m_ui->verticalLayout->sizeHint().width() + wd), height()};
        resize(size);
    }
}

void AutoExpandableDialog::focusText()
{
    if (m_excludeExtension)
    {
        const QString text = this->text();
        const QString extension = Path(text).extension();
        m_ui->textEdit->setSelection(0, (text.length() - extension.length()));
    }
    else
    {
        m_ui->textEdit->selectAll();
    }
    m_ui->textEdit->setFocus(Qt::PopupFocusReason);
}
