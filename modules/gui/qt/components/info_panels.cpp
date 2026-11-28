/*****************************************************************************
 * info_panels.cpp : Panels for the information dialogs
 ****************************************************************************
 * Copyright (C) 2006-2007 the VideoLAN team
 * $Id$
 *
 * Authors: Clément Stenac <zorglub@videolan.org>
 *          Jean-Baptiste Kempf <jb@videolan.org>
 *          Ilkka Ollakka <ileoo@videolan.org>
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

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "qt.hpp"
#include "components/info_panels.hpp"
#include "components/interface_widgets.hpp"
#include "info_widgets.hpp"
#include "util/theme.hpp"
#include "dialogs/fingerprintdialog.hpp"
#include "adapters/chromaprint.hpp"

#include <cassert>
#include <vlc_url.h>
#include <vlc_meta.h>

#include <QFontInfo>
#include <QTreeWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QStringList>
#include <QGridLayout>
#include <QLineEdit>
#include <QLabel>
#include <QTextEdit>
#include <QRegularExpression>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QHelpEvent>
#include <QToolTip>

/************************************************************************
 * Single panels
 ************************************************************************/

/**
 * First Panel - Meta Info
 * All the usual MetaData are displayed and can be changed.
 **/
MetaPanel::MetaPanel( QWidget *parent,
                      intf_thread_t *_p_intf )
                      : QWidget( parent ), p_intf( _p_intf )
{
    QGridLayout *metaLayout = new QGridLayout( this );
    metaLayout->setVerticalSpacing( 0 );

    QFont smallFont = QApplication::font();
    smallFont.setPixelSize( QFontInfo( smallFont ).pixelSize() - Theme::instance()->pt( 1 ) );
    smallFont.setBold( true );

    int line = 0; /* Counter for GridLayout */
    p_input = NULL;
    QLabel *label;

#define ADD_META( string, widget, col, colspan ) {                        \
    label = new QLabel( qfu( string ) ); label->setFont( smallFont );     \
    label->setContentsMargins( 3, 2, 0, 0 );                              \
    metaLayout->addWidget( label, line++, col, 1, colspan );              \
    widget = new QLineEdit;                                               \
    label->setBuddy( widget );                                            \
    widget->setAccessibleName( qfu( string ) );                           \
    metaLayout->addWidget( widget, line, col, 1, colspan );               \
    connect( widget, &QLineEdit::textEdited, this, &MetaPanel::enterEditMode ); \
}

    /* Title, artist and album*/
    ADD_META( VLC_META_TITLE, title_text, 0, 10 ); line++;
    ADD_META( VLC_META_ARTIST, artist_text, 0, 10 ); line++;
    ADD_META( VLC_META_ALBUM, collection_text, 0, 7 );

    /* Date */
    label = new QLabel( qfu( VLC_META_DATE ) );
    label->setFont( smallFont ); label->setContentsMargins( 3, 2, 0, 0 );
    metaLayout->addWidget( label, line - 1, 7, 1, 2 );

    /* Date (Should be in years) */
    date_text = new QLineEdit;
    date_text->setAccessibleName( qfu( VLC_META_DATE ) );
    label->setBuddy( date_text );
    date_text->setAlignment( Qt::AlignRight );
    date_text->setInputMask("0000");
    date_text->setMaximumWidth( 140 );
    metaLayout->addWidget( date_text, line, 7, 1, -1 );
    line++;

    /* Genre Name */
    /* TODO List id3genres.h is not includable yet ? */
    ADD_META( VLC_META_GENRE, genre_text, 0, 7 );

    /* Number - on the same line */
    label = new QLabel( qfu( VLC_META_TRACK_NUMBER ) );
    label->setFont( smallFont ); label->setContentsMargins( 3, 2, 0, 0 );
    metaLayout->addWidget( label, line - 1, 7, 1, 3  );

    seqnum_text = new QLineEdit;
    seqnum_text->setAccessibleName( qfu( VLC_META_TRACK_NUMBER ) );
    label->setBuddy( seqnum_text );
    seqnum_text->setMaximumWidth( 64 );
    seqnum_text->setAlignment( Qt::AlignRight );
    metaLayout->addWidget( seqnum_text, line, 7, 1, 1 );

    label = new QLabel( "/" ); label->setFont( smallFont );
    metaLayout->addWidget( label, line, 8, 1, 1 );

    seqtot_text = new QLineEdit;
    seqtot_text->setAccessibleName( qtr( "Track total" ) );
    seqtot_text->setMaximumWidth( 64 );
    seqtot_text->setAlignment( Qt::AlignRight );
    metaLayout->addWidget( seqtot_text, line, 9, 1, 1 );
    line++;

    /* Now Playing - Useful for live feeds (HTTP, DVB, ETC...) */
    ADD_META( VLC_META_NOW_PLAYING, nowplaying_text, 0, 7 );
    nowplaying_text->setReadOnly( true ); line--;

    /* Language on the same line */
    ADD_META( VLC_META_LANGUAGE, language_text, 7, -1 ); line++;
    ADD_META( VLC_META_PUBLISHER, publisher_text, 0, 7 );

    fingerprintButton = new QPushButton( qtr("&Fingerprint") );
    fingerprintButton->setToolTip( qtr( "Find meta data using audio fingerprinting" ) );
    fingerprintButton->setVisible( false );
    metaLayout->addWidget( fingerprintButton, line, 7 , 3, -1 );
    connect( fingerprintButton, &QPushButton::clicked, this, &MetaPanel::fingerprint );

    line++;

    lblURL = new QLabel;
    lblURL->setOpenExternalLinks( true );
    lblURL->setTextFormat( Qt::RichText );
    lblURL->setMaximumWidth( 128 );
    metaLayout->addWidget( lblURL, line -1, 7, 1, -1 );

    ADD_META( VLC_META_COPYRIGHT, copyright_text, 0,  7 ); line++;

    /* ART_URL */
    art_cover = new CoverArtLabel( this, p_intf );
    metaLayout->addWidget( art_cover, line, 7, 6, 3, Qt::AlignLeft );

    ADD_META( VLC_META_ENCODED_BY, encodedby_text, 0, 7 ); line++;

    label = new QLabel( qtr( N_("Comments") ) ); label->setFont( smallFont );
    label->setContentsMargins( 3, 2, 0, 0 );
    metaLayout->addWidget( label, line++, 0, 1, 7 );
    description_text = new QTextEdit;
    description_text->setAccessibleName( qtr( "Comments" ) );
    label->setBuddy( description_text );
    description_text->setAcceptRichText( false );
    description_text->setTabChangesFocus( true ); /* Tab leaves, as in a field */
    metaLayout->addWidget( description_text, line, 0, 1, 7 );
    connect( description_text, &QTextEdit::textChanged, this, &MetaPanel::enterEditMode );
    line++;

    /* VLC_META_SETTING: Useless */
    /* ADD_META( TRACKID )  Useless ? */
    /* ADD_URI - Do not show it, done outside */

    metaLayout->setColumnStretch( 1, 20 );
    metaLayout->setColumnMinimumWidth ( 1, 80 );
    metaLayout->setRowStretch( line, 10 );
#undef ADD_META

    connect( seqnum_text, &QLineEdit::textEdited, this, &MetaPanel::enterEditMode );
    connect( seqtot_text, &QLineEdit::textEdited, this, &MetaPanel::enterEditMode );

    connect( date_text, &QLineEdit::textEdited, this, &MetaPanel::enterEditMode );
//    connect( THEMIM->getIM(), &InputManager::artChanged, this, &MetaPanel::enterEditMode );

    /* We are not yet in Edit Mode */
    b_inEditMode = false;
}

/**
 * Update all the MetaData and art on an "item-changed" event
 **/
void MetaPanel::update( input_item_t *p_item )
{
    if( !p_item )
    {
        clear();
        return;
    }

    /* Don't update if you are in edit mode */
    if( b_inEditMode ) return;
    p_input = p_item;

    char *psz_meta;
#define UPDATE_META( meta, widget ) {                                   \
    psz_meta = input_item_Get##meta( p_item );                          \
    widget->setText( !EMPTY_STR( psz_meta ) ? qfu( psz_meta ) : "" );   \
    free( psz_meta ); }

#define UPDATE_META_INT( meta, widget ) {           \
    psz_meta = input_item_Get##meta( p_item );      \
    if( !EMPTY_STR( psz_meta ) )                    \
        widget->setValue( atoi( psz_meta ) ); }     \
    free( psz_meta );

    /* Name / Title */
    psz_meta = input_item_GetTitleFbName( p_item );
    if( psz_meta )
    {
        title_text->setText( qfu( psz_meta ) );
        free( psz_meta );
    }
    else
        title_text->setText( "" );

    /* URL / URI */
    psz_meta = input_item_GetURI( p_item );
    if( !EMPTY_STR( psz_meta ) )
        emit uriSet( qfu( psz_meta ) );
    fingerprintButton->setVisible( Chromaprint::isSupported( QString( psz_meta ) ) );
    free( psz_meta );

    /* Other classic though */
    UPDATE_META( Artist, artist_text );
    UPDATE_META( Genre, genre_text );
    UPDATE_META( Copyright, copyright_text );
    UPDATE_META( Album, collection_text );
    disconnect( description_text, &QTextEdit::textChanged, this,
                &MetaPanel::enterEditMode );
    UPDATE_META( Description, description_text );
    connect( description_text, &QTextEdit::textChanged, this, &MetaPanel::enterEditMode );
    UPDATE_META( Language, language_text );
    UPDATE_META( Publisher, publisher_text );
    UPDATE_META( EncodedBy, encodedby_text );

    UPDATE_META( Date, date_text );
    UPDATE_META( TrackNum, seqnum_text );
    UPDATE_META( TrackTotal, seqtot_text );

    /* Now Playing || ES Now Playing */
    psz_meta = input_item_GetNowPlayingFb( p_item );
    if( !EMPTY_STR( psz_meta ) )
        nowplaying_text->setText( qfu( psz_meta ) );
    free( psz_meta );

    /* URL */
    psz_meta = input_item_GetURL( p_item );
    if( !EMPTY_STR( psz_meta ) )
    {
        QString newURL = qfu(psz_meta);
        if( currentURL != newURL )
        {
            currentURL = newURL;
            lblURL->setText( "<a href='" + currentURL + "'>" +
                             currentURL.remove( QRegularExpression( ".*://") ) + "</a>" );
        }
    }
    free( psz_meta );
#undef UPDATE_META_INT
#undef UPDATE_META

    // If a artURL is available as a local file, directly display it !

    QString file;
    char *psz_art = input_item_GetArtURL( p_item );
    if( psz_art )
    {
        char *psz = vlc_uri2path( psz_art );
        free( psz_art );
        file = qfu( psz );
        free( psz );
    }

    art_cover->showArtUpdate( file );
    art_cover->setItem( p_item );
}

/**
 * Save the MetaData, triggered by parent->save Button
 **/
void MetaPanel::saveMeta()
{
    if( p_input == NULL )
        return;

    /* now we read the modified meta data */
    input_item_SetTitle(  p_input, qtu( title_text->text() ) );
    input_item_SetArtist( p_input, qtu( artist_text->text() ) );
    input_item_SetAlbum(  p_input, qtu( collection_text->text() ) );
    input_item_SetGenre(  p_input, qtu( genre_text->text() ) );
    input_item_SetTrackNum(  p_input, qtu( seqnum_text->text() ) );
    input_item_SetTrackTotal(  p_input, qtu( seqtot_text->text() ) );
    input_item_SetDate(  p_input, qtu( date_text->text() ) );
    input_item_SetLanguage(  p_input, qtu( language_text->text() ) );

    input_item_SetCopyright( p_input, qtu( copyright_text->text() ) );
    input_item_SetPublisher( p_input, qtu( publisher_text->text() ) );
    input_item_SetDescription( p_input, qtu( description_text->toPlainText() ) );

    input_item_WriteMeta( VLC_OBJECT(THEPL), p_input );

    /* Reset the status of the mode. No need to emit any signal because parent
       is the only caller */
    b_inEditMode = false;
}


bool MetaPanel::isInEditMode()
{
    return b_inEditMode;
}

void MetaPanel::enterEditMode()
{
    setEditMode( true );
}

void MetaPanel::setEditMode( bool b_editing )
{
    b_inEditMode = b_editing;
    if( b_editing )emit editing();
}

/*
 * Clear all the metadata widgets
 */
void MetaPanel::clear()
{
    title_text->clear();
    artist_text->clear();
    genre_text->clear();
    copyright_text->clear();
    collection_text->clear();
    seqnum_text->clear();
    seqtot_text->clear();
    disconnect( description_text, &QTextEdit::textChanged, this,
                &MetaPanel::enterEditMode );
    description_text->clear();
    connect( description_text, &QTextEdit::textChanged, this, &MetaPanel::enterEditMode );
    date_text->clear();
    language_text->clear();
    nowplaying_text->clear();
    publisher_text->clear();
    encodedby_text->clear();
    art_cover->clear();
    fingerprintButton->setVisible( false );

    setEditMode( false );
    emit uriSet( "" );
}

void MetaPanel::fingerprint()
{
    FingerprintDialog *dialog = new FingerprintDialog( this, p_intf, p_input );
    connect( dialog, &FingerprintDialog::metaApplied, this, &MetaPanel::fingerprintUpdate );
    dialog->setAttribute( Qt::WA_DeleteOnClose, true );
    dialog->show();
}

void MetaPanel::fingerprintUpdate( input_item_t *p_item )
{
    update( p_item );
    setEditMode( true );
}

/**
 * Second Panel - Shows the extra metadata in a tree, non editable.
 **/
ExtraMetaPanel::ExtraMetaPanel( QWidget *parent ) : QWidget( parent )
{
     QGridLayout *layout = new QGridLayout(this);

     QLabel *topLabel = new QLabel( qtr( "Extra metadata and other information"
                 " are shown in this panel.\n" ) );
     topLabel->setWordWrap( true );
     layout->addWidget( topLabel, 0, 0 );

     extraMeta = new QTableWidget( this );
     extraMeta->setAccessibleName( qtr( "Metadata" ) );
     extraMeta->setAlternatingRowColors( true );
     extraMeta->setColumnCount( 2 );
     extraMeta->horizontalHeader()->hide();
     extraMeta->verticalHeader()->hide();

     extraMeta->horizontalHeader()->setStretchLastSection(true);
     extraMeta->resizeRowsToContents();

     extraMeta->setVerticalScrollMode( QAbstractItemView::ScrollPerPixel );
     extraMeta->setHorizontalScrollMode( QAbstractItemView::ScrollPerPixel );

     extraMeta->setSelectionBehavior( QAbstractItemView::SelectRows );

     extraMeta->setEditTriggers( QAbstractItemView::NoEditTriggers );
     extraMeta->setSelectionMode( QAbstractItemView::SingleSelection );

     layout->addWidget( extraMeta, 1, 0 );
}

/**
 * Update the Extra Metadata from p_meta->i_extras
 **/
void ExtraMetaPanel::update( input_item_t *p_item )
{
    extraMeta->setRowCount(0);

    if( !p_item )
        return;

    vlc_mutex_locker meta_lock( &p_item->lock );
    vlc_meta_t *p_meta = p_item->p_meta;

    if( !p_meta )
        return;

    struct AddRowHelper {
        AddRowHelper( QTableWidget* target ) : target( target ) { }

        void operator()( char const* psz_key, char const* psz_value )
        {
            int idx = target->rowCount();

            target->insertRow( idx );

            QTableWidgetItem *key = new QTableWidgetItem( qfu( psz_key ) );

            key->setTextAlignment( Qt::AlignRight );
            key->setFlags( key->flags() ^ Qt::ItemIsSelectable );

            target->setItem( idx, 0, key );
            target->setItem( idx, 1, new QTableWidgetItem( qfu( psz_value ) ) );
        }

        QTableWidget* target;

    } add_row ( extraMeta );

    if( char const* psz_disc = vlc_meta_Get( p_meta,  vlc_meta_DiscNumber ) )
        add_row( VLC_META_DISCNUMBER, psz_disc );

    char ** ppsz_keys = vlc_meta_CopyExtraNames( p_meta );
    if( ppsz_keys )
    {
        for( int i = 0; ppsz_keys[i]; ++i )
        {
            add_row( ppsz_keys[i], vlc_meta_GetExtra( p_meta, ppsz_keys[i] ) );
            free( ppsz_keys[i] );
        }

        free( ppsz_keys );
    }

    extraMeta->verticalHeader()->resizeSections( QHeaderView::ResizeToContents );
}

/**
 * Clear the ExtraMetaData Tree
 **/
void ExtraMetaPanel::clear()
{
    extraMeta->clear();
}

/* 2.1.4 / 2.1.5: a top-level item is an overline heading, its children the
 * rows of a card under it, with a hairline between them. Each cell draws its
 * part of the row's card, so the tree keeps its columns and keyboard for
 * screen readers; the key column fits its widest key, at least InfoKeyW. */
class InfoCardDelegate : public QStyledItemDelegate
{
public:
    explicit InfoCardDelegate( QObject *parent ) : QStyledItemDelegate( parent ) {}

    void paint( QPainter *p, const QStyleOptionViewItem &option,
                const QModelIndex &index ) const override
    {
        using namespace RedesignTokens;
        const Theme *t = Theme::instance();
        const QRect cell = option.rect;
        const Qt::LayoutDirection dir = option.direction;
        p->save();
        if( !index.parent().isValid() )
        {
            p->setFont( t->font( Theme::Overline ) );
            p->setPen( t->color( Theme::Dim ) );
            /* room for the focus ring before the text, which would cut its first letter */
            const int ring = 2 * Size::FocusRing;
            p->drawText( cell.adjusted( ring, 0, -ring, -t->px( Dialogs::InfoHeadingBelow ) ),
                         QStyle::visualAlignment( dir, Qt::AlignLeading | Qt::AlignBottom )
                         | Qt::TextSingleLine, index.data().toString() );
            if( currentRow( option, index ) )
                Theme::paintFocusRing( p, cell, t->metric( Theme::RadiusXs ) );
            p->restore();
            return;
        }
        const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>( option.widget );
        /* the row's two cells, which can end short of the viewport's edge */
        const QRect area = view ? view->visualRect( index.sibling( index.row(), 0 ) )
                                  | view->visualRect( index.sibling( index.row(), 1 ) ) : cell;
        const bool first = index.row() == 0;
        const bool last = index.row() == index.model()->rowCount( index.parent() ) - 1;
        const int radius = t->px( Size::RadiusLg );
        /* the whole row's card, its rounded ends past the cell unless first
         * or last, clipped to this cell */
        QRectF card( area.left(), cell.top(), area.width(), cell.height() );
        card.adjust( .5, first ? .5 : -radius, -.5, last ? -.5 : radius );
        QPainterPath path;
        path.addRoundedRect( card, radius, radius );
        p->setClipRect( cell );
        p->setRenderHint( QPainter::Antialiasing );
        p->setPen( QPen( t->ink( InkAlpha::Divider ), Size::Hairline ) );
        p->setBrush( t->color( Theme::Raised ) );
        p->drawPath( path );
        if( !first )
        {
            p->setPen( QPen( t->ink( InkAlpha::Hairline ), Size::Hairline ) );
            p->drawLine( QPointF( card.left(), cell.top() + .5 ),
                         QPointF( card.right(), cell.top() + .5 ) );
        }
        /* the current row, its ring across both cells */
        if( currentRow( option, index ) )
            Theme::paintFocusRing( p, QRectF( area.left(), cell.top(), area.width(), cell.height() ),
                                   t->metric( Theme::RadiusXs ) );
        const bool key = index.column() == 0;
        p->setFont( t->font( Theme::Body ) );
        p->setPen( t->color( key ? Theme::Mute : Theme::Text ) );
        const QRect text = textRect( option, key );
        p->drawText( text, QStyle::visualAlignment( dir, Qt::AlignLeading | Qt::AlignVCenter ),
                     p->fontMetrics().elidedText( index.data().toString(), Qt::ElideRight,
                                                  text.width() ) );
        p->restore();
    }

    /* a cut key or value shows in full in a tooltip */
    bool helpEvent( QHelpEvent *e, QAbstractItemView *view,
                    const QStyleOptionViewItem &option, const QModelIndex &index ) override
    {
        if( e->type() != QEvent::ToolTip || !index.parent().isValid() )
            return QStyledItemDelegate::helpEvent( e, view, option, index );
        const QString s = index.data().toString();
        if( QFontMetrics( Theme::instance()->font( Theme::Body ) ).width( s )
            > textRect( option, index.column() == 0 ).width() )
            QToolTip::showText( e->globalPos(), s, view );
        else
            QToolTip::hideText();
        return true;
    }

    QSize sizeHint( const QStyleOptionViewItem &, const QModelIndex &index ) const override
    {
        using namespace RedesignTokens;
        const Theme *t = Theme::instance();
        if( !index.parent().isValid() )   /* spans the row: no width for the key column */
            return QSize( 0, ( index.row() ? t->px( Dialogs::InfoGroupGap ) : 0 )
                             + QFontMetrics( t->font( Theme::Overline ) ).height()
                             + t->px( Dialogs::InfoHeadingBelow ) );
        const QFontMetrics fm( t->font( Theme::Body ) );
        const int textW = fm.width( index.data().toString() );
        const int w = index.column() == 0
                    ? t->px( Dialogs::InfoRowPadX ) + t->px( Dialogs::InfoKeyGap )
                      + qMax( t->px( Dialogs::InfoKeyW ), textW )
                    : textW + t->px( Dialogs::InfoRowPadX );
        /* the bitrate graph's row asks for its own height */
        return QSize( w, qMax( fm.height() + 2 * t->px( Dialogs::InfoRowPadY ),
                               index.data( Qt::SizeHintRole ).toSize().height() ) );
    }

private:
    /* the keyboard's current row, in either cell: with no selection, the
     * row's ring is the only place sighted keyboard users see it */
    static bool currentRow( const QStyleOptionViewItem &option, const QModelIndex &index )
    {
        const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>( option.widget );
        if( !view || !Theme::showsFocus( view ) )
            return false;
        const QModelIndex current = view->currentIndex();
        return current.row() == index.row() && current.parent() == index.parent();
    }

    /* the key after the card's inset, the value after the key's gap */
    static QRect textRect( const QStyleOptionViewItem &option, bool key )
    {
        using namespace RedesignTokens;
        const Theme *t = Theme::instance();
        const QRect cell = option.rect;
        const int padX = t->px( Dialogs::InfoRowPadX );
        return QStyle::visualRect( option.direction, cell,
                cell.adjusted( key ? padX : 0, 0, key ? -t->px( Dialogs::InfoKeyGap ) : -padX, 0 ) );
    }
};

/* A row's value and its unit in one column (2.1.5); the key cell, where the
 * keyboard's current index stays, reads both to a screen reader */
static void setStat( QTreeWidgetItem *item, const QString &value )
{
    const QString unit = item->data( 1, Qt::UserRole ).toString();
    item->setText( 1, unit.isEmpty() || value.isEmpty() ? value : value + ' ' + unit );
    item->setData( 0, Qt::AccessibleTextRole, value.isEmpty() ? QString()
                   : item->text( 0 ) + QLatin1String( ", " ) + item->text( 1 ) );
}

/* The Codec and Statistics trees: cards of rows, no header, decoration,
 * indentation or selection */
static void setupInfoCards( QTreeWidget *tree )
{
    tree->setProperty( "role", "infoCards" );
    tree->setColumnCount( 2 );
    tree->setHeaderHidden( true );
    tree->header()->setSectionResizeMode( 0, QHeaderView::ResizeToContents );
    /* the values take what the keys leave, elided with a tooltip: the
     * stretched last section never gets narrower than its last size set by
     * hand, the default 100 px, which a narrow dialog cannot fit */
    tree->header()->resizeSection( 1, 0 );
    tree->setRootIsDecorated( false );
    tree->setItemsExpandable( false );
    tree->setIndentation( 0 );
    tree->setSelectionMode( QAbstractItemView::NoSelection );
    tree->setItemDelegate( new InfoCardDelegate( tree ) );
    /* the view repaints only the current cell; the ring spans the row */
    QObject::connect( tree->selectionModel(), &QItemSelectionModel::currentChanged,
                      tree->viewport(), [tree]() { tree->viewport()->update(); } );
    /* the cards sit on the dialog's surface, not the tab pane's panel, so
     * the Dim headings keep their contrast (2.1.4) */
    tree->parentWidget()->setBackgroundRole( QPalette::Base );
    tree->parentWidget()->setAutoFillBackground( true );
}

/**
 * Third panel - Stream info
 * Display all codecs and muxers info that we could gather.
 **/
InfoPanel::InfoPanel( QWidget *parent ) : QWidget( parent )
{
     QGridLayout *layout = new QGridLayout(this);

     /* 2.1.4: a card of key / value rows under each "STREAM 0 · VIDEO" */
     InfoTree = new QTreeWidget(this);
     setupInfoCards( InfoTree );
     InfoTree->setAccessibleName( qtr( "Codec" ) );
     /* the stock help line, for screen readers only (2.1.4 shows none) */
     InfoTree->setAccessibleDescription( qtr( "Information about what your media or"
              " stream is made of.\nMuxer, Audio and Video Codecs, Subtitles "
              "are shown." ) );
     layout->addWidget(InfoTree, 0, 0 );
}

/**
 * Update the Codecs information on parent->update()
 **/
void InfoPanel::update( input_item_t *p_item)
{
    if( !p_item )
    {
        clear();
        return;
    }

    InfoTree->clear();
    /* the core names the type with the same catalogue: _("Type") */
    const QString typeKey = qtr( "Type" );

    vlc_mutex_locker locker( &p_item->lock );

    for( int i = 0; i< p_item->i_categories ; i++)
    {
        const info_category_t *cat = p_item->pp_categories[i];
        QString heading = qfu( cat->psz_name );
        QTreeWidgetItem *current_item = new QTreeWidgetItem();
        InfoTree->addTopLevelItem( current_item );
        current_item->setFirstColumnSpanned( true );

        for( int j = 0 ; j < cat->i_infos ; j++ )
        {
            const QString name = qfu( cat->pp_infos[j]->psz_name );
            const QString value = qfu( cat->pp_infos[j]->psz_value );
            if( name == typeKey )
                heading += QString::fromUtf8( " \xC2\xB7 " ) + value;   /* middle dot */
            QTreeWidgetItem *child_item = new QTreeWidgetItem();
            child_item->setText( 0, name );
            setStat( child_item, value );
            current_item->addChild(child_item);
        }
        current_item->setText( 0, heading );
        current_item->setExpanded(true);
    }
}

/**
 * Clear the tree
 **/
void InfoPanel::clear()
{
    InfoTree->clear();
}

/**
 * Save all the information to a file
 * Not yet implemented.
 **/
/*
void InfoPanel::saveCodecsInfo()
{}
*/

/**
 * Fourth Panel - Stats
 * Displays the Statistics for reading/displaying in a tree
 */
InputStatsPanel::InputStatsPanel( QWidget *parent ): QWidget( parent )
{
     QVBoxLayout *layout = new QVBoxLayout(this);

     StatsTree = new QTreeWidget(this);
     setupInfoCards( StatsTree );
     StatsTree->setAccessibleName( qtr( "Statistics" ) );
     /* the stock help line, for screen readers only (2.1.5 shows none) */
     StatsTree->setAccessibleDescription( qtr( "Current"
                 " media / stream " "statistics") );

/* 2.1.5: the unit follows the value ("7 488 frames"), see update() */
#define CREATE_TREE_ITEM( itemName, itemText, itemValue, unit ) {              \
    itemName = new QTreeWidgetItem( QStringList() << itemText );               \
    itemName->setData( 1, Qt::UserRole, QString( unit ) );                     \
    setStat( itemName, itemValue ); }

#define CREATE_CATEGORY( catName, itemText ) {                           \
    CREATE_TREE_ITEM( catName, itemText , "", "" );                      \
    StatsTree->addTopLevelItem( catName );                               \
    catName->setFirstColumnSpanned( true );                              \
    catName->setExpanded( true );    }

#define CREATE_AND_ADD_TO_CAT( itemName, itemText, itemValue, catName, unit ){ \
    CREATE_TREE_ITEM( itemName, itemText, itemValue, unit );                   \
    catName->addChild( itemName ); }

    /* Create the main categories, the input first (2.1.5) */
    CREATE_CATEGORY( input, qtr("Input/Read") );
    CREATE_CATEGORY( video, qtr("Video") );
    CREATE_CATEGORY( audio, qtr("Audio") );

    CREATE_AND_ADD_TO_CAT( read_media_stat, qtr("Media data size"),
                           "0", input , "KiB" );
    CREATE_AND_ADD_TO_CAT( input_bitrate_stat, qtr("Input bitrate"),
                           "0", input, "kb/s" );
    /* a row of the card under the bitrate (a grandchild would need a
     * disclosure triangle) */
    input_bitrate_graph = new QTreeWidgetItem();
    input->addChild( input_bitrate_graph );
    CREATE_AND_ADD_TO_CAT( demuxed_stat, qtr("Demuxed data size"), "0", input, "KiB") ;
    CREATE_AND_ADD_TO_CAT( stream_bitrate_stat, qtr("Content bitrate"),
                           "0", input, "kb/s" );
    CREATE_AND_ADD_TO_CAT( corrupted_stat, qtr("Discarded (corrupted)"),
                           "0", input, "" );
    CREATE_AND_ADD_TO_CAT( discontinuity_stat, qtr("Dropped (discontinued)"),
                           "0", input, "" );

    CREATE_AND_ADD_TO_CAT( vdecoded_stat, qtr("Decoded"),
                           "0", video, qtr("blocks") );
    CREATE_AND_ADD_TO_CAT( vdisplayed_stat, qtr("Displayed"),
                           "0", video, qtr("frames") );
    CREATE_AND_ADD_TO_CAT( vlost_frames_stat, qtr("Lost"),
                           "0", video, qtr("frames") );

    CREATE_AND_ADD_TO_CAT( adecoded_stat, qtr("Decoded"),
                           "0", audio, qtr("blocks") );
    CREATE_AND_ADD_TO_CAT( aplayed_stat, qtr("Played"),
                           "0", audio, qtr("buffers") );
    CREATE_AND_ADD_TO_CAT( alost_stat, qtr("Lost"), "0", audio, qtr("buffers") );

#undef CREATE_AND_ADD_TO_CAT
#undef CREATE_CATEGORY
#undef CREATE_TREE_ITEM

    input->setExpanded( true );
    video->setExpanded( true );
    audio->setExpanded( true );

    layout->addWidget(StatsTree, 4 );

    statsView = new VLCStatsView( this );
    statsView->setFrameStyle( QFrame::NoFrame );
    /* decorative: the rows above give the bitrate (QGraphicsView takes Tab) */
    statsView->setFocusPolicy( Qt::NoFocus );
    statsView->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Fixed );
    input_bitrate_graph->setSizeHint( 1, QSize(0, 100) );
    /* inside the card's inset, as the rows' text */
    const int padX = Theme::instance()->px( RedesignTokens::Dialogs::InfoRowPadX );
    const int padY = Theme::instance()->px( RedesignTokens::Dialogs::InfoRowPadY );
    QLabel *graphLabel = new QLabel;
    /* the accent as text: AccentText, readable on the light card */
    auto applyTheme = [graphLabel]() {
        graphLabel->setText( QString( "<font style=\"color:%1\">%2</font><br/>%3" )
                .arg( Theme::instance()->color( Theme::AccentText ).name() )
                .arg( qtr("Last 60 seconds") )
                .arg( qtr("Overall") ) );
    };
    applyTheme();
    connect( Theme::instance(), &Theme::changed, graphLabel, applyTheme );
    /* the row's key cell is the label widget: the same words for the reader */
    input_bitrate_graph->setData( 0, Qt::AccessibleTextRole,
                                  QString( qtr("Last 60 seconds") + QLatin1String( ", " ) + qtr("Overall") ) );
    graphLabel->setContentsMargins( padX, padY, 0, padY );
    QWidget *graph = new QWidget;
    QHBoxLayout *graphLayout = new QHBoxLayout( graph );
    graphLayout->setContentsMargins( 0, padY, padX, padY );
    graphLayout->addWidget( statsView );
    StatsTree->setItemWidget( input_bitrate_graph, 0, graphLabel );
    StatsTree->setItemWidget( input_bitrate_graph, 1, graph );
}

void InputStatsPanel::hideEvent( QHideEvent * event )
{
    statsView->reset();
    QWidget::hideEvent( event );
}

/**
 * Update the Statistics
 **/
void InputStatsPanel::update( input_item_t *p_item )
{
    if ( !isVisible() ) return;
    assert( p_item );

    vlc_mutex_locker(&p_item->lock);
    if( p_item->p_stats == NULL )
        return;

    vlc_mutex_lock( &p_item->p_stats->lock );

#define UPDATE_INT( widget, calc... ) \
    setStat( widget, QString::number( (qulonglong)calc ) )

#define UPDATE_FLOAT( widget, calc ) \
    setStat( widget, QString().setNum(calc, 'f', 0) )

    UPDATE_INT( read_media_stat, (p_item->p_stats->i_read_bytes / 1024 ) );
    UPDATE_FLOAT( input_bitrate_stat,  (float)(p_item->p_stats->f_input_bitrate *  8000 ));
    UPDATE_INT( demuxed_stat,    (p_item->p_stats->i_demux_read_bytes / 1024 ) );
    UPDATE_FLOAT( stream_bitrate_stat, (float)(p_item->p_stats->f_demux_bitrate *  8000 ));
    UPDATE_INT( corrupted_stat,      p_item->p_stats->i_demux_corrupted );
    UPDATE_INT( discontinuity_stat,  p_item->p_stats->i_demux_discontinuity );

    statsView->addValue( p_item->p_stats->f_input_bitrate * 8000 );

    /* Video */
    UPDATE_INT( vdecoded_stat,     p_item->p_stats->i_decoded_video );
    UPDATE_INT( vdisplayed_stat,   p_item->p_stats->i_displayed_pictures );
    UPDATE_INT( vlost_frames_stat, p_item->p_stats->i_lost_pictures );

    /* Audio*/
    UPDATE_INT( adecoded_stat, p_item->p_stats->i_decoded_audio );
    UPDATE_INT( aplayed_stat,  p_item->p_stats->i_played_abuffers );
    UPDATE_INT( alost_stat,    p_item->p_stats->i_lost_abuffers );

#undef UPDATE_INT
#undef UPDATE_FLOAT

    vlc_mutex_unlock(& p_item->p_stats->lock );
}

void InputStatsPanel::clear()
{
}
