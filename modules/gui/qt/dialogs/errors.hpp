/*****************************************************************************
 * errors.hpp : Errors
 ****************************************************************************
 * Copyright (C) 2006 the VideoLAN team
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb (at) videolan.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#ifndef QVLC_ERRORS_DIALOG_H_
#define QVLC_ERRORS_DIALOG_H_ 1

#include "util/qvlcframe.hpp"
#include "util/singleton.hpp"

#include <QList>
#include <QPair>

class QCheckBox;
class QPushButton;
class QLabel;
class QTextBlockFormat;
class QTextCursor;
class QTextEdit;
class QTimer;

class ErrorsDialog : public QVLCDialog, public Singleton<ErrorsDialog>
{
    Q_OBJECT
public:

    void addError( const QString&, const QString&, int failedId = -1 );
private:
    virtual ~ErrorsDialog();
    ErrorsDialog( intf_thread_t * );
    void add( const QString&, const QString& );
    void updateBody();
    void writeEntry( QTextCursor &, int, bool );
    QTextBlockFormat spacedBlock() const;
    void setFailedItem( int );
    void showEmpty( bool );

    QLabel *icon;
    QLabel *title;
    QTextEdit *body;
    QLabel *empty;
    QPushButton *retryButton, *closeButton, *clearButton;
    QCheckBox *stopShowing;
    QTimer *fitTimer; /* a queued fitHeight while shown */
    enum { MaxEntries = 50 }; /* the newest errors kept */
    QList<QPair<QString, QString> > entries; /* title, text */
    int failedId; /* the playlist item whose open failed, or -1 */
private slots:
    void close();
    void clear();
    void retry();
    void dontShow();
    void applyTheme();
    void fitHeight();

    friend class    Singleton<ErrorsDialog>;
};

#endif
