/*****************************************************************************
 * errors.cpp : Errors
 ****************************************************************************
 * Copyright ( C ) 2006 the VideoLAN team
 * $Id$
 *
 * Authors: Clément Stenac <zorglub@videolan.org>
 *          Jean-Baptiste Kempf <jb@videolan.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * ( at your option ) any later version.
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
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "dialogs/errors.hpp"
#include "dialogs_provider.hpp"
#include "util/redesign_icons.hpp"
#include "util/theme.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QDesktopWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QtMath>

#include <vlc_playlist.h>

using namespace RedesignTokens;

ErrorsDialog::ErrorsDialog( intf_thread_t *_p_intf )
             : QVLCDialog( (QWidget*)_p_intf->p_sys->p_mi, _p_intf ), failedId( -1 )
{
    setWindowTitle( qtr( "Errors" ) );
    setWindowRole( "vlc-errors" );
    /* a modal sheet in the design (1.6.5): Close only, no min/max */
    setWindowFlags( sheetWindowFlags() );

    Theme *t = Theme::instance();
    resize( t->px( Dialogs::ErrorW ), t->px( Dialogs::ErrorH ) );
    QGridLayout *layout = new QGridLayout( this );

    /* DESIGN_SPEC 7 (1.6.5): a round error icon, the latest title, the
     * explanation in the body font with only the MRL in mono */
    icon = new QLabel;
    icon->setProperty( "role", "errorIcon" );
    icon->setFixedSize( t->px( Dialogs::ErrorIcon ), t->px( Dialogs::ErrorIcon ) );
    icon->setAlignment( Qt::AlignCenter );

    title = new QLabel;
    title->setFont( t->font( Theme::PanelTitle ) );
    title->setWordWrap( true );
    title->setTextFormat( Qt::PlainText );  /* any module's text: no markup */
    title->setTextInteractionFlags( Qt::TextSelectableByMouse );

    /* plain text, no box (QSS role "hint"): a read-only field, as stock's,
     * so the keys scroll it once several errors pile up */
    body = new QTextEdit;
    body->setReadOnly( true );
    body->setFont( t->font( Theme::Body ) );
    body->setProperty( "role", "hint" );
    body->setAccessibleName( qtr( "Error details" ) );
    body->setFrameShape( QFrame::NoFrame );
    body->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    /* an MRL (a %-encoded long name) can be one word wider than the dialog */
    body->setWordWrapMode( QTextOption::WrapAtWordBoundaryOrAnywhere );
    body->document()->setDocumentMargin( 0 );

    /* after Clear: the list says it is empty, centred where it was */
    empty = new QLabel( qtr( "No errors" ) );
    empty->setFont( t->font( Theme::Body ) );
    empty->setProperty( "role", "hint" );
    empty->setAlignment( Qt::AlignCenter );
    empty->hide();

    stopShowing = new QCheckBox( qtr( "Hide future errors" ) );
    /* checked means hidden: the option says whether errors show */
    stopShowing->setChecked( !var_InheritBool( p_intf, "qt-error-dialogs" ) );

    /* the footer: Show log and Clear on the left, Close then the accent
     * Retry on the right */
    QPushButton *logButton = new QPushButton( qtr( "Show &log" ), this );
    logButton->setProperty( "role", "link" );
    logButton->setToolTip( qtr( "Open the messages window" ) );
    clearButton = new QPushButton( qtr( "Cl&ear" ), this );
    clearButton->setProperty( "role", "link" );
    clearButton->setToolTip( qtr( "Clear the errors listed" ) );
    closeButton = new QPushButton( qtr( "&Close" ), this );
    /* Enter keeps closing (QVLCDialog): no button is the default */
    logButton->setAutoDefault( false );
    clearButton->setAutoDefault( false );
    closeButton->setAutoDefault( false );
    retryButton = new QPushButton( qtr( "&Retry" ), this );
    retryButton->setProperty( "role", "primary" );
    retryButton->setAutoDefault( false ); /* Enter keeps closing (QVLCDialog) */
    retryButton->setToolTip( qtr( "Open the media that failed again" ) );
    retryButton->hide();

    QHBoxLayout *foot = new QHBoxLayout;
    foot->addWidget( logButton );
    foot->addWidget( clearButton );
    foot->addStretch( 1 );
    foot->addWidget( closeButton );
    foot->addWidget( retryButton );

    layout->addWidget( icon, 0, 0, 2, 1, Qt::AlignTop );
    layout->addWidget( title, 0, 1 );
    layout->addWidget( body, 1, 1 );
    layout->addWidget( empty, 0, 0, 2, 2 );
    layout->addWidget( stopShowing, 2, 1 );
    layout->addLayout( foot, 3, 0, 1, 2 );
    layout->setColumnStretch( 1, 1 );
    layout->setRowStretch( 1, 1 );

    setTabOrder( body, stopShowing );
    setTabOrder( stopShowing, logButton );
    setTabOrder( logButton, clearButton );
    setTabOrder( clearButton, closeButton );
    setTabOrder( closeButton, retryButton );

    BUTTONACT( closeButton, close );
    BUTTONACT( clearButton, clear );
    BUTTONACT( retryButton, retry );
    connect( logButton, &QPushButton::clicked, THEDP, &DialogsProvider::messagesDialog );
    /* toggled, not clicked: assistive tools toggle without a click */
    connect( stopShowing, &QCheckBox::toggled, this, &ErrorsDialog::dontShow );
    /* the glyph and the MRL colour follow the theme and the screen scale */
    connect( t, &Theme::changed, this, &ErrorsDialog::applyTheme );
    /* shown, a burst of errors (a playlist of dead files) is fitted once */
    fitTimer = new QTimer( this );
    fitTimer->setSingleShot( true );
    fitTimer->setInterval( 0 );
    connect( fitTimer, &QTimer::timeout, this, &ErrorsDialog::fitHeight );
    applyTheme();
}

ErrorsDialog::~ErrorsDialog()
{
}

void ErrorsDialog::setFailedItem( int id )
{
    failedId = id;
    retryButton->setVisible( id >= 0 );
}

/* failedId: the playlist item whose open failed (DialogHandler), or -1 */
void ErrorsDialog::addError( const QString& title, const QString& text, int failedId )
{
    /* another error (a snapshot, a record) leaves the Retry of an earlier
     * failed open alone while it is shown; once dismissed it is gone */
    if( failedId >= 0 || !isVisible() )
        setFailedItem( failedId );
    add( title, text );
}

void ErrorsDialog::add( const QString& title, const QString& text )
{
    showEmpty( false );
    this->title->setText( title );
    /* a bounded list: a playlist of dead streams fails once per item */
    const bool full = entries.count() >= MaxEntries;
    if( full )
        entries.removeFirst();
    entries.append( qMakePair( title, text ) );
    const bool shows = var_InheritBool( p_intf, "qt-error-dialogs" );
    if( shows )
    {
        /* errors show: the box may still say hidden from before a Reset */
        QSignalBlocker blocker( stopShowing );
        stopShowing->setChecked( false );
    }
    if( isVisible() )
    {
        /* shown, even after "Hide future errors": only the new one is laid out */
        QTextCursor c( body->document() );
        if( full )
        {
            c.movePosition( QTextCursor::End );
            c.movePosition( QTextCursor::StartOfBlock, QTextCursor::KeepAnchor );
            c.removeSelectedText();
            c.deletePreviousChar();  /* the oldest block's separator */
        }
        if( entries.count() > 1 )
        {
            /* the previous latest error names its title, under the new one */
            QTextCharFormat bold;
            bold.setFontWeight( QFont::Bold );
            c.movePosition( QTextCursor::Start );
            c.insertText( entries[entries.count() - 2].first + QChar( QChar::LineSeparator ), bold );
            c.movePosition( QTextCursor::Start );
            c.insertBlock( spacedBlock() );
            c.movePosition( QTextCursor::Start );
        }
        writeEntry( c, entries.count() - 1, false );
        if( !fitTimer->isActive() )
            fitTimer->start();
    }
    /* hidden, nothing is laid out: the text is built when it opens */
    else if( shows )
    {
        /* built before show: the dialog opens centred at its fitted height */
        updateBody();
        /* on open: the keys on Retry when it is offered, else on Close */
        ( retryButton->isHidden() ? closeButton : retryButton )->setFocus();
        show();
    }
}

void ErrorsDialog::applyTheme()
{
    Theme *t = Theme::instance();
    const int glyph = t->px( Dialogs::ErrorGlyph );
    icon->setPixmap( t->icon( RedesignIcons::IconError, Theme::Error, QSize( glyph, glyph ) )
                         .pixmap( glyph, glyph ) );
    if( isVisible() )
        updateBody();
}

/* a blank line above every error but the latest, as a paragraph gap */
QTextBlockFormat ErrorsDialog::spacedBlock() const
{
    QTextBlockFormat format;
    format.setTopMargin( body->fontMetrics().lineSpacing() );
    return format;
}

/* entries[i] at the cursor; the latest error's title is the heading, older
 * ones name theirs in bold */
void ErrorsDialog::writeEntry( QTextCursor &c, int i, bool withTitle )
{
    /* shortcut: the MRL is found as a quoted word, as the core's "unable
     * to open the MRL '%s'" puts it; mark it up if other messages need it */
    static const QRegularExpression quoted( QStringLiteral( "'(\\S+)'" ) );
    Theme *t = Theme::instance();
    const QTextCharFormat plain;
    QTextCharFormat bold, mono;
    bold.setFontWeight( QFont::Bold );
    mono.setFontFamily( t->font( Theme::Mono ).family() );
    mono.setForeground( t->color( Theme::Text ) );
    /* the text's own line breaks stay inside its block */
    const QString text = QString( entries[i].second )
                             .replace( QLatin1Char( '\n' ), QChar( QChar::LineSeparator ) );
    if( withTitle )
        c.insertText( entries[i].first + QChar( QChar::LineSeparator ), bold );
    int done = 0;
    QRegularExpressionMatchIterator it = quoted.globalMatch( text );
    while( it.hasNext() )
    {
        const QRegularExpressionMatch match = it.next();
        c.insertText( text.mid( done, match.capturedStart( 1 ) - done ), plain );
        c.insertText( match.captured( 1 ), mono );
        done = match.capturedEnd( 1 );
    }
    c.insertText( text.mid( done ), plain );
}

void ErrorsDialog::updateBody()
{
    body->clear();
    QTextCursor c( body->document() );
    for( int i = entries.count() - 1; i >= 0; i-- )
    {
        if( i < entries.count() - 1 )
            c.insertBlock( spacedBlock() );
        writeEntry( c, i, i < entries.count() - 1 );
    }
    body->verticalScrollBar()->setValue( 0 );  /* the latest error on top */
    fitHeight();
}

void ErrorsDialog::fitHeight()
{
    fitTimer->stop();  /* fitted now: a queued fit would redo it */
    /* as tall as the details (1.6.5), up to 60% of the screen; past that
     * they scroll; after Clear it keeps its size */
    if( entries.isEmpty() )
        return;
    ensurePolished();
    layout()->activate();  /* the title's new text may have changed its lines */
    const QRect work = QApplication::desktop()->availableGeometry( this );
    const int rest = height() - body->height();
    /* hidden, the field has not laid its text out at its width yet */
    QTextDocument *doc = body->document();
    doc->setTextWidth( body->contentsRect().width() );
    const int details = qCeil( doc->size().height() ) + 2 * body->frameWidth();
    const int h = qMin( rest + details, work.height() * 3 / 5 );
    /* the field's own minimum (its scroll bar's) is taller than a line */
    body->setMinimumHeight( h - rest );
    layout()->activate();  /* else resize() clamps to the old minimum */
    resize( width(), h );
    /* the fit is where it opens, not a floor: past the field's own
     * minimum the user can make it shorter and the details scroll */
    body->setMinimumHeight( qMin( h - rest, body->minimumSizeHint().height() ) );
    /* grown while shown: keep the bottom edge on the screen */
    const QRect frame = frameGeometry();
    if( isVisible() && frame.bottom() > work.bottom() )
        move( x(), qMax( work.top(), y() - ( frame.bottom() - work.bottom() ) ) );
}

void ErrorsDialog::close()
{
    hide();
}

void ErrorsDialog::clear()
{
    entries.clear();
    body->clear();
    title->clear();
    setFailedItem( -1 );
    showEmpty( true );
    closeButton->setFocus();  /* Clear, disabled now, had it */
}

void ErrorsDialog::showEmpty( bool b )
{
    empty->setVisible( b );
    icon->setVisible( !b );
    title->setVisible( !b );
    body->setVisible( !b );
    clearButton->setEnabled( !b );
}

/* P5-3: open the media that failed again, while it is in the playlist */
void ErrorsDialog::retry()
{
    if( failedId >= 0 )
    {
        vlc_playlist_locker pl_lock( THEPL );
        playlist_item_t *item = playlist_ItemGetById( THEPL, failedId );
        if( item )
            playlist_ViewPlay( THEPL, NULL, item );
    }
    hide();
}

void ErrorsDialog::dontShow()
{
    config_PutInt( p_intf, "qt-error-dialogs", !stopShowing->isChecked() );
}
