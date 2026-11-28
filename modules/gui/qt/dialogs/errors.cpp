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
#include "input_manager.hpp"
#include "util/redesign_icons.hpp"
#include "util/theme.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDesktopWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QTimer>

#include <vlc_input.h>
#include <vlc_playlist.h>

using namespace RedesignTokens;

static const ushort ZeroWidthSpace = 0x200B;  /* a break mark in the MRL */

ErrorsDialog::ErrorsDialog( intf_thread_t *_p_intf )
             : QVLCDialog( (QWidget*)_p_intf->p_sys->p_mi, _p_intf ), failedItem( NULL )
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

    body = new QLabel;
    body->setFont( t->font( Theme::Body ) );
    body->setProperty( "role", "hint" );
    body->setWordWrap( true );
    body->setTextFormat( Qt::RichText );
    body->setAlignment( Qt::AlignLeft | Qt::AlignTop );
    /* selectable text, not a field: no caret, no focus ring, no Tab stop */
    body->setTextInteractionFlags( Qt::TextSelectableByMouse );
    body->setFocusPolicy( Qt::NoFocus );
    /* the label's own menu would copy the MRL's break marks (updateBody) */
    body->setContextMenuPolicy( Qt::CustomContextMenu );
    connect( body, &QWidget::customContextMenuRequested, this, [this]( const QPoint &pos ) {
        QMenu menu;
        QAction *copy = menu.addAction( qtr( "&Copy" ), [this] {
            QApplication::clipboard()->setText( body->selectedText().remove( QChar( ZeroWidthSpace ) ) );
        } );
        copy->setEnabled( body->hasSelectedText() );
        menu.addAction( qtr( "Select All" ), [this] {
            QTextDocument doc;
            doc.setHtml( body->text() );
            body->setSelection( 0, doc.characterCount() - 1 );
        } );
        menu.exec( body->mapToGlobal( pos ) );
    } );
    /* plain text, no box: it scrolls only once several errors pile up */
    scroll = new QScrollArea;
    scroll->setFrameShape( QFrame::NoFrame );
    scroll->setWidgetResizable( true );
    scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    scroll->setWidget( body );
    scroll->setFocusPolicy( Qt::NoFocus );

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
    layout->addWidget( scroll, 1, 1 );
    layout->addWidget( empty, 0, 0, 2, 2 );
    layout->addWidget( stopShowing, 2, 1 );
    layout->addLayout( foot, 3, 0, 1, 2 );
    layout->setColumnStretch( 1, 1 );
    layout->setRowStretch( 1, 1 );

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
    /* shown, a burst of errors (a playlist of dead files) is laid out once */
    fitTimer = new QTimer( this );
    fitTimer->setSingleShot( true );
    fitTimer->setInterval( 0 );
    connect( fitTimer, &QTimer::timeout, this, &ErrorsDialog::updateBody );
    applyTheme();
}

ErrorsDialog::~ErrorsDialog()
{
    if( failedItem )
        input_item_Release( failedItem );
}

void ErrorsDialog::setFailedItem( input_item_t *item )
{
    if( item )
        input_item_Hold( item );
    if( failedItem )
        input_item_Release( failedItem );
    failedItem = item;
    retryButton->setVisible( item != NULL );
}

/* fromCore: from vlc_dialog_display_error, which any module may call */
void ErrorsDialog::addError( const QString& title, const QString& text, bool fromCore )
{
    /* Retry only for a failed open. The error is queued ahead of the next
     * item's "input-current", so the input here is the one that failed; a
     * snapshot or record error comes from a playing input instead, and
     * leaves the Retry of an earlier failed open alone. */
    input_thread_t *input = fromCore ? THEMIM->getInput() : NULL;
    if( input )
    {
        const int64_t state = var_GetInteger( input, "state" );
        if( state != PLAYING_S && state != PAUSE_S )
            setFailedItem( input_GetItem( input ) );
    }
    add( title, text );
}

void ErrorsDialog::add( const QString& title, const QString& text )
{
    showEmpty( false );
    this->title->setText( title );
    /* a bounded list: a playlist of dead streams fails once per item */
    if( entries.count() >= MaxEntries )
        entries.removeFirst();
    entries.append( qMakePair( title, text ) );
    /* hidden, nothing is laid out: the text is built when it opens */
    if ( var_InheritBool( p_intf, "qt-error-dialogs" ) )
    {
        /* errors show: the box may still say hidden from before a Reset */
        QSignalBlocker blocker( stopShowing );
        stopShowing->setChecked( false );
        if( !isVisible() )
        {
            /* built before show: the dialog opens centred at its fitted height */
            updateBody();
            /* on open: the keys on Retry when it is offered, else on Close */
            ( retryButton->isHidden() ? closeButton : retryButton )->setFocus();
        }
        else if( !fitTimer->isActive() )
            fitTimer->start();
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

void ErrorsDialog::updateBody()
{
    /* shortcut: the MRL is found as a quoted word, as the core's "unable
     * to open the MRL '%s'" puts it; mark it up if other messages need it */
    static const QRegularExpression quoted( QStringLiteral( "'(\\S+)'" ) );
    fitTimer->stop();  /* built now: a queued fit would redo it */
    Theme *t = Theme::instance();
    const QString mono = QString( "<span style=\"font-family:'%1'; color:%2\">" )
                             .arg( t->font( Theme::Mono ).family(),
                                   t->color( Theme::Text ).name() );
    QStringList html, plain;
    for( int i = 0; i < entries.count(); i++ )
    {
        const QString &text = entries[i].second;
        QString part;
        int done = 0;
        QRegularExpressionMatchIterator it = quoted.globalMatch( text );
        while( it.hasNext() )
        {
            const QRegularExpressionMatch match = it.next();
            /* the label wraps at words only, and an MRL (a %-encoded long
             * name) can be one word wider than the dialog: it may break
             * after any character, at an invisible zero-width space */
            QString mrl;
            foreach( const QChar c, match.captured( 1 ) )
            {
                mrl += c;
                if( !c.isHighSurrogate() )
                    mrl += QChar( ZeroWidthSpace );
            }
            part += text.mid( done, match.capturedStart() - done ).toHtmlEscaped()
                  + mono + mrl.toHtmlEscaped() + QLatin1String( "</span>" );
            done = match.capturedEnd();
        }
        part += text.mid( done ).toHtmlEscaped();
        part.replace( QLatin1Char( '\n' ), QLatin1String( "<br>" ) );
        /* the latest error's title is the heading; older ones name theirs */
        if( i < entries.count() - 1 )
        {
            part = QString( "<b>%1</b><br>%2" ).arg( entries[i].first.toHtmlEscaped(), part );
            plain.prepend( entries[i].first + QLatin1Char( '\n' ) + text );
        }
        else
            plain.prepend( text );
        html.prepend( part );
    }
    body->setText( html.join( QLatin1String( "<br><br>" ) ) );
    /* screen readers get the text without the MRL's break marks */
    body->setAccessibleName( plain.join( QLatin1String( "\n\n" ) ) );

    /* as tall as the details (1.6.5), up to 60% of the screen; past that
     * they scroll; after Clear it keeps its size */
    if( entries.isEmpty() )
        return;
    ensurePolished();
    layout()->activate();  /* the title's new text may have changed its lines */
    const QRect work = QApplication::desktop()->availableGeometry( this );
    const int rest = height() - scroll->height();
    const int h = qMin( rest + body->heightForWidth( scroll->width() ), work.height() * 3 / 5 );
    /* the scroll area's own minimum (its scroll bar's) is taller than a line */
    scroll->setMinimumHeight( h - rest );
    layout()->activate();  /* else resize() clamps to the old minimum */
    resize( width(), h );
    /* the fit is where it opens, not a floor: past the scroll area's own
     * minimum the user can make it shorter and the details scroll */
    scroll->setMinimumHeight( qMin( h - rest, scroll->minimumSizeHint().height() ) );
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
    setFailedItem( NULL );
    showEmpty( true );
    closeButton->setFocus();  /* Clear, disabled now, had it */
}

void ErrorsDialog::showEmpty( bool b )
{
    empty->setVisible( b );
    icon->setVisible( !b );
    title->setVisible( !b );
    scroll->setVisible( !b );
    clearButton->setEnabled( !b );
}

/* P5-3: open the media that failed again, while it is in the playlist */
void ErrorsDialog::retry()
{
    if( failedItem )
    {
        vlc_playlist_locker pl_lock( THEPL );
        playlist_item_t *item = playlist_ItemGetByInput( THEPL, failedItem );
        if( item )
            playlist_ViewPlay( THEPL, NULL, item );
    }
    hide();
}

void ErrorsDialog::dontShow()
{
    config_PutInt( p_intf, "qt-error-dialogs", !stopShowing->isChecked() );
}
