/*****************************************************************************
 * extended.cpp : Extended controls - Undocked
 ****************************************************************************
 * Copyright (C) 2006-2008 the VideoLAN team
 * $Id$
 *
 * Authors: Clément Stenac <zorglub@videolan.org>
 *          Jean-Baptiste Kempf <jb@videolan.org>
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

#include <cassert>

#include "dialogs/extended.hpp"

#include "main_interface.hpp" /* the dock and the breakpoints */
#include "input_manager.hpp"
#include "dialogs_provider.hpp"
#include "actions_manager.hpp"   /* EXTENDED_ACTION, PLAYLIST_ACTION */
#include "menus.hpp"                    /* MENU_KEY_EFFECTS */
#include "components/playlist/playlist_panel.hpp"
#include "util/customwidgets.hpp"      /* withHotkey */
#include "util/qvlcframe.hpp"          /* sheetWindowFlags */
#include "util/theme.hpp"
#include "util/redesign_icons.hpp"

#include <QApplication>
#include <QBoxLayout>
#include <QGridLayout>
#include <QKeyEvent>
#include <QAbstractButton>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionTab>
#include <QStylePainter>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <vlc_modules.h>

using namespace RedesignTokens;

namespace
{

/* A page that scrolls vertically, with the sheet's body padding */
QScrollArea *scrolled( QWidget *page )
{
    const int pad = Theme::instance()->px( Effects::BodyPad );
    QWidget *inner = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout( inner );
    layout->setContentsMargins( pad, pad, pad, pad );
    layout->addWidget( page );
    /* spare height collects below the page, not in its rows */
    layout->addStretch( 1 );
    QScrollArea *area = new QScrollArea;
    area->setWidgetResizable( true );
    area->setFrameShape( QFrame::NoFrame );
    area->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    /* not a Tab stop of its own: Tab scrolls to the control it reaches */
    area->setFocusPolicy( Qt::NoFocus );
    /* taller than the sheet, the page scrolls instead of squeezing its
     * rows (the equalizer's preamp and 2 Pass at 125 %) */
    inner->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Minimum );
    area->setWidget( inner );
    return area;
}

/* The sub-pages' tab widget: asPages() hides its bar, which Qt 5.6 still
 * counts in the size hints (it leaves out only an auto-hidden one): the
 * pages scrolled for the bar's height with every control in view */
class SheetPages : public QTabWidget
{
public:
    QSize sizeHint() const Q_DECL_OVERRIDE
    {
        return QTabWidget::sizeHint() - QSize( 0, tabBar()->sizeHint().height() );
    }
    QSize minimumSizeHint() const Q_DECL_OVERRIDE
    {
        return QTabWidget::minimumSizeHint() - QSize( 0, tabBar()->minimumSizeHint().height() );
    }
};

/* Sub-pages are reached from "More": no tab bar, and only the page shown
 * counts for the size, or the Essential page would scroll as long as the
 * Colors one */
void asPages( QTabWidget *pages )
{
    QTabBar *bar = pages->findChild<QTabBar *>( QString(), Qt::FindDirectChildrenOnly );
    if( bar )
        bar->hide();
    /* the sheet pads the body: a page's own layout margins set its
     * groups in from the edge the Equalizer and Synchronization keep */
    for( int i = 0; i < pages->count(); i++ )
        if( QLayout *page = pages->widget( i )->layout() )
            page->setContentsMargins( 0, 0, 0, 0 );
    const auto fit = [pages]( int current ) {
        for( int i = 0; i < pages->count(); i++ )
        {
            const QSizePolicy::Policy p = i == current ? QSizePolicy::Preferred
                                                       : QSizePolicy::Ignored;
            pages->widget( i )->setSizePolicy( p, p );
        }
    };
    QObject::connect( pages, &QTabWidget::currentChanged, pages, fit );
    fit( pages->currentIndex() );
}

/* QTabBar elides a label for the whole tab: Qt 5.6's style sheet style
 * counts no padding for the label (SE_TabBarTabText), so in the narrow
 * drawer the padded label was clipped at both ends instead. This bar
 * elides for the padded width; the rest is QTabBar's own painting.
 * shortcut: paints only what this bar uses (no scroll buttons, tear or
 * moved tab); drop it once the Qt contrib counts style sheet padding */
class SheetTabBar : public QTabBar
{
public:
    explicit SheetTabBar( QWidget *parent ) : QTabBar( parent ) {}

protected:
    void paintEvent( QPaintEvent * ) Q_DECL_OVERRIDE
    {
        QStylePainter p( this );
        if( drawBase() )
        {
            QStyleOptionTabBarBase base;
            base.initFrom( this );
            base.shape = shape();
            base.documentMode = documentMode();
            /* as QTabBar: the whole bar unless the style overlaps it */
            QStyleOptionTab shapeOnly;
            shapeOnly.shape = shape();
            const int overlap = style()->pixelMetric( QStyle::PM_TabBarBaseOverlap, &shapeOnly, this );
            if( overlap > 0 )
                base.rect = QRect( 0, height() - overlap, width(), overlap );
            for( int i = 0; i < count(); i++ )
                base.tabBarRect |= tabRect( i );
            base.selectedTabRect = tabRect( currentIndex() );
            p.drawPrimitive( QStyle::PE_FrameTabBarBase, base );
        }
        /* the current tab last, over its neighbours */
        for( int i = 0; i < count(); i++ )
            if( i != currentIndex() )
                drawTab( p, i );
        if( currentIndex() >= 0 )
            drawTab( p, currentIndex() );
    }

private:
    void drawTab( QStylePainter &p, int i )
    {
        QStyleOptionTab tab;
        initStyleOption( &tab, i );
        /* the style sheet's tab: tabPadX and the focus ring on each side */
        const int label = tab.rect.width() - 2 * Theme::instance()->px( Size::ButtonPadX );
        tab.text = fontMetrics().elidedText( tabText( i ), elideMode(), label, Qt::TextShowMnemonic );
        p.drawControl( QStyle::CE_TabBarTab, tab );
    }
};

class SheetTabs : public QTabWidget
{
public:
    explicit SheetTabs( QWidget *parent ) : QTabWidget( parent )
    {
        setTabBar( new SheetTabBar( this ) );
    }

protected:
    /* QTabWidget puts the corner a base line lower than the tabs and ends
     * it on the pane: "More" takes the tabs' own box, top and bottom.
     * These are the events after which QTabWidget lays the corner out. */
    bool event( QEvent *e ) Q_DECL_OVERRIDE
    {
        const bool handled = QTabWidget::event( e );
        switch( e->type() )
        {
            case QEvent::Resize:
            case QEvent::Show:
            case QEvent::LayoutRequest:
            case QEvent::StyleChange:
            case QEvent::FontChange:
                alignCorner();
                break;
            default:
                break;
        }
        return handled;
    }

private:
    void alignCorner()
    {
        QWidget *corner = cornerWidget( Qt::TopRightCorner );
        if( !corner || count() == 0 )
            return;
        const QRect tab = tabBar()->tabRect( 0 ).translated( tabBar()->pos() );
        corner->setGeometry( corner->x(), tab.y(), corner->width(), tab.height() );
    }
};

/* the main window's central stack, NULL without one (Qt only as dialog
 * provider) */
QWidget *centralStack( intf_thread_t *p_intf )
{
    MainInterface *p_mi = p_intf->p_sys->p_mi;
    return p_mi ? p_mi->getCentralStack() : NULL;
}

/* the layout the stack sits in, which the sheet docks into */
QBoxLayout *dockBeside( QWidget *over )
{
    if( !over )
        return NULL;
    QBoxLayout *dock = qobject_cast<QBoxLayout *>( over->parentWidget()->layout() );
    assert( dock );
    return dock;
}

}

ExtendedDialog::ExtendedDialog( intf_thread_t *_p_intf )
               : SidePanel( dockBeside( centralStack( _p_intf ) ), centralStack( _p_intf ) ),
                 p_intf( _p_intf )
{
    MainInterface *p_mi = p_intf->p_sys->p_mi;
    setObjectName( "effectsSheet" );
    setAccessibleName( qtr( "Effects and filters" ) );
    setWindowTitle( qtr( "Adjustments and Effects" ) );
    setWindowRole( "vlc-extended" );

    Theme *t = Theme::instance();
    QVBoxLayout *layout = new QVBoxLayout( content );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( t->px( Effects::TabsPadTop ) );

    /* Header: title, close */
    head = new QHBoxLayout;
    head->setContentsMargins( t->px( Effects::HeadPadLeft ), t->px( Effects::HeadPadTop ),
                              t->px( Effects::HeadPadRight ), 0 );
    QLabel *title = new QLabel( qtr( "Effects and filters" ), content );
    title->setFont( t->font( Theme::PanelTitle ) );
    head->addWidget( title, 1 );
    QToolButton *close = new QToolButton( content );
    const int glyphPx = t->px( Effects::CloseGlyph );
    close->setIcon( Theme::themedIcon( RedesignIcons::IconClose, Theme::Text2 ) );
    close->setIconSize( QSize( glyphPx, glyphPx ) );
    close->setFixedSize( t->px( Effects::CloseButton ), t->px( Effects::CloseButton ) );
    close->setAccessibleName( qtr( "Close effects" ) );
    /* the deck's Effects button names the same shortcut */
    close->setToolTip( withHotkey( p_intf, qtr( "Close effects" ), MENU_KEY_EFFECTS ) );
    connect( close, &QToolButton::clicked, this, &QWidget::hide );
    head->addWidget( close );
    layout->addLayout( head );

    mainTabW = new SheetTabs( content );
    mainTabW->setObjectName( "effectsTabs" );
    mainTabW->setDocumentMode( true );
    /* the drawer is narrow: a long tab shortens, no scroll arrows under "More" */
    mainTabW->setUsesScrollButtons( false );
    mainTabW->setElideMode( Qt::ElideRight );

    /* AUDIO effects */
    audioTab = new SheetPages;

    equal = new Equalizer( p_intf, audioTab );
    connect( equal, &Equalizer::configChanged, this, &ExtendedDialog::putAudioConfig );
    audioTab->addTab( equal, qtr( "Equalizer" ) );

    Compressor *compres = new Compressor( p_intf, audioTab );
    connect( compres, &Compressor::configChanged, this, &ExtendedDialog::putAudioConfig );
    audioTab->addTab( compres, qtr( "Compressor" ) );

    Spatializer *spatial = new Spatializer( p_intf, audioTab );
    connect( spatial, &Spatializer::configChanged, this, &ExtendedDialog::putAudioConfig );
    audioTab->addTab( spatial, qtr( "Spatializer" ) );

    StereoWidener *stereowiden = new StereoWidener( p_intf, audioTab );
    connect( stereowiden, &StereoWidener::configChanged, this, &ExtendedDialog::putAudioConfig );
    audioTab->addTab( stereowiden, qtr( "Stereo Widener" ) );

    QWidget *advancedTab = new QWidget;
    QGridLayout *advancedTabLayout = new QGridLayout;

    PitchShifter *pitchshifter = new PitchShifter( p_intf, audioTab );
    connect( pitchshifter, &PitchShifter::configChanged, this, &ExtendedDialog::putAudioConfig );

    advancedTabLayout->setColumnStretch( 1, 10 );
    advancedTabLayout->addWidget( pitchshifter );

    advancedTab->setLayout( advancedTabLayout );
    audioTab->addTab( advancedTab, qtr( "Advanced" ) );
    asPages( audioTab );

    mainTabW->insertTab( AUDIO_TAB, scrolled( audioTab ), qtr( "Equalizer" ) );

    /* Video Effects */
    videoTab = new SheetPages;
    videoEffect = new ExtVideo( p_intf, videoTab );
    connect( videoEffect, &ExtVideo::configChanged, this, &ExtendedDialog::putVideoConfig );
    asPages( videoTab );

    mainTabW->insertTab( VIDEO_TAB, scrolled( videoTab ), qtr( "Video" ) );

    syncW = new SyncControls( p_intf, NULL );
    mainTabW->insertTab( SYNCHRO_TAB, scrolled( syncW ), qtr( "Synchronization" ) );

    if( module_exists( "v4l2" ) )
    {
        ExtV4l2 *v4l2 = new ExtV4l2( p_intf, NULL );
        mainTabW->insertTab( V4L2_TAB, scrolled( v4l2 ), qtr( "v4l2 controls" ) );
    }

    /* a tab shortened in the narrow drawer still names itself */
    for( int i = 0; i < mainTabW->count(); i++ )
        mainTabW->setTabToolTip( i, mainTabW->tabText( i ) );

    /* "More": every other existing panel */
    moreButton = new QToolButton( mainTabW );
    moreButton->setText( qtr( "More" ) );
    moreButton->setAccessibleName( qtr( "More effects" ) );
    moreButton->setToolTip( qtr( "More effects" ) );
    moreButton->setPopupMode( QToolButton::InstantPopup );
    moreButton->setCheckable( true );
    moreButton->setToolButtonStyle( Qt::ToolButtonTextOnly );
    QMenu *moreMenu = new QMenu( moreButton );
    /* by page, the first (a top tab) has none; the theme's menus draw a
     * section as a plain line, so each Advanced page names its group */
    static const char * const audioIcons[] = { NULL, RedesignIcons::EffectCompressor,
        RedesignIcons::EffectSpatializer, RedesignIcons::EffectWidener, RedesignIcons::EffectAdvanced };
    static const char * const videoIcons[] = { NULL, RedesignIcons::EffectCrop,
        RedesignIcons::EffectColors, RedesignIcons::EffectGeometry, RedesignIcons::EffectOverlay,
        RedesignIcons::EffectAdvanced };
    const struct {
        QTabWidget *pages; QString title; QString advanced;
        const char * const *icons; int iconCount;
    } groups[] = {
        { audioTab, qtr( "Audio Effects" ), qtr( "Advanced audio" ),
          audioIcons, (int)( sizeof( audioIcons ) / sizeof( audioIcons[0] ) ) },
        { videoTab, qtr( "Video Effects" ), qtr( "Advanced video" ),
          videoIcons, (int)( sizeof( videoIcons ) / sizeof( videoIcons[0] ) ) },
    };
    for( size_t g = 0; g < sizeof( groups ) / sizeof( groups[0] ); g++ )
    {
        QTabWidget *pages = groups[g].pages;
        moreMenu->addSection( groups[g].title );
        for( int i = 1; i < pages->count(); i++ )
        {
            /* Advanced is each group's last page */
            QAction *action = moreMenu->addAction( i == pages->count() - 1
                ? groups[g].advanced : pages->tabText( i ) );
            if( i < groups[g].iconCount )
                action->setIcon( Theme::themedIcon( groups[g].icons[i], Theme::Text2 ) );
            connect( action, &QAction::triggered,
                     this, [this, pages, i]() { showPage( pages, i ); } );
        }
    }
    moreButton->setMenu( moreMenu );
    moreButton->setObjectName( "effectsMore" );
    /* the tabs' height (SheetTabs puts the corner on their box) and the
     * sheet's right padding: the arrow stays in */
    QTabBar *tabs = mainTabW->findChild<QTabBar *>( QString(), Qt::FindDirectChildrenOnly );
    if( tabs )
        moreButton->setFixedHeight( tabs->sizeHint().height() );
    moreCorner = new QWidget( mainTabW );
    QHBoxLayout *cornerLayout = new QHBoxLayout( moreCorner );
    cornerLayout->setContentsMargins( 0, 0, t->px( Effects::TabsPadX ), 0 );
    cornerLayout->addWidget( moreButton, 0, Qt::AlignTop );
    mainTabW->setCornerWidget( moreCorner, Qt::TopRightCorner );
    /* the left padding as a corner too: a tab-bar offset in the style
     * sheet moves the bar past the corners, the tabs then ran under "More" */
    QWidget *leftPad = new QWidget( mainTabW );
    ( new QHBoxLayout( leftPad ) )->setContentsMargins( t->px( Effects::TabsPadX ), 0, 0, 0 );
    mainTabW->setCornerWidget( leftPad, Qt::TopLeftCorner );

    /* the top tabs lead to each group's first page */
    connect( mainTabW, &QTabWidget::tabBarClicked, this, [this]( int i ) {
        if( i == AUDIO_TAB )
            audioTab->setCurrentIndex( 0 );
        else if( i == VIDEO_TAB )
            videoTab->setCurrentIndex( 0 );
    } );
    connect( audioTab, &QTabWidget::currentChanged, this, &ExtendedDialog::updateMore );
    connect( videoTab, &QTabWidget::currentChanged, this, &ExtendedDialog::updateMore );

    layout->addWidget( mainTabW, 1 );
    connect( mainTabW, &QTabWidget::currentChanged, this, &ExtendedDialog::currentTabChanged );

    /* Save, on the Audio and Video tabs */
    QHBoxLayout *foot = new QHBoxLayout;
    const int pad = t->px( Effects::BodyPad );
    foot->setContentsMargins( pad, 0, pad, pad );
    foot->addStretch( 1 );
    m_applyButton = new QPushButton( qtr("&Save"), content );
    m_applyButton->setEnabled( false );
    foot->addWidget( m_applyButton );
    layout->addLayout( foot );
    connect( m_applyButton, &QPushButton::clicked, this, &ExtendedDialog::saveConfig );
    /* the row is outside the pages' scroll areas: while the page shown
     * scrolls, its bar takes the column's right edge in from Save's */
    const auto alignSave = [this, foot, pad, t]() {
        const QScrollArea *page = qobject_cast<QScrollArea *>( mainTabW->currentWidget() );
        const QScrollBar *bar = page ? page->verticalScrollBar() : NULL;
        const bool scrolls = bar && bar->maximum() > bar->minimum();
        foot->setContentsMargins( pad, 0, pad + ( scrolls ? t->px( Size::ScrollBarW ) : 0 ), pad );
    };
    for( int i = 0; i < mainTabW->count(); i++ )
        if( QScrollArea *page = qobject_cast<QScrollArea *>( mainTabW->widget( i ) ) )
            connect( page->verticalScrollBar(), &QScrollBar::rangeChanged, this, alignSave );
    connect( mainTabW, &QTabWidget::currentChanged, this, alignSave );

    /* every slider and box of the panels is named after its label */
    nameFromLabels( content );

    /* the filter groups are checkable group boxes */
    dropEarlyAccessibles( content );

    connect( THEMIM->getIM(), &InputManager::playingStatusChanged, this, &ExtendedDialog::changedItem );
    connect( t, &Theme::changed, this, static_cast<void (QWidget::*)()>( &QWidget::update ) );

    if( !dock )
    {
        /* a window of its own (no main interface, e.g. -I skins2): a
         * sheet with Close only, as the dialogs */
        setWindowFlags( sheetWindowFlags() );
        setWindowOpacity( var_InheritFloat( p_intf, "qt-opacity" ) );
        QVBoxLayout *frame = new QVBoxLayout( this );
        frame->setContentsMargins( 0, 0, 0, 0 );
        frame->addWidget( content );
        if( !restoreGeometry( getSettings()->value("EPanel/geometry").toByteArray() ) )
            resize( t->px( Effects::SheetW ), sizeHint().height() );
        return;
    }

    setBreakpoint( p_mi->getBreakpoints()->current() );
    connect( p_mi->getBreakpoints(), &BreakpointWatcher::changed,
             this, &ExtendedDialog::setBreakpoint );

    /* the docked playlist takes the right side back; the separate playlist
     * window (PlaylistDialog) says PLAYLIST_ACTION too, and leaves it */
    connect( THEDP, &DialogsProvider::panelShown, this, [this, p_mi]( int action, bool shown ) {
        PlaylistPanel *docked = p_mi->findChild<PlaylistPanel *>();
        if( action == PLAYLIST_ACTION && shown && docked && docked->isVisible() )
            hide();
    } );
}

ExtendedDialog::~ExtendedDialog()
{
    if( !dock )
        getSettings()->setValue("EPanel/geometry", saveGeometry());
}

void ExtendedDialog::showEvent( QShowEvent *e )
{
    QWidget::showEvent( e );
    THEDP->setPanelShown( EXTENDED_ACTION, true );
    /* back from a minimised window: no slide, the focus stays */
    if( !dock || e->spontaneous() )
        return;
    /* where the keys go back to: the deck's Effects button only when
     * Tab took them there (it takes no focus from a click) */
    if( !isAncestorOf( QApplication::focusWidget() ) )
        focusBefore = QApplication::focusWidget();
    slideIn();
    if( drawer )
    {
        /* a window of its own: take the keys, Esc gives them back */
        raise();
        activateWindow();
    }
    mainTabW->setFocus();
}

void ExtendedDialog::hideEvent( QHideEvent *e )
{
    QWidget::hideEvent( e );
    /* a minimised main window hides the sheet too: it stays open */
    if( e->spontaneous() )
        return;
    THEDP->setPanelShown( EXTENDED_ACTION, false );
    /* else Qt passes the focus on to the next deck button, which then
     * takes the arrow keys from the player (Esc, Ctrl+E and the X alike) */
    if( dock && isAncestorOf( QApplication::focusWidget() ) )
    {
        QWidget *to = focusBefore && focusBefore->isVisible()
                    ? focusBefore.data() : dockParent->window();
        to->window()->activateWindow();
        to->setFocus( Qt::OtherFocusReason );
    }
}

void ExtendedDialog::setBreakpoint( BreakpointWatcher::Size bp )
{
    const bool xs = bp == BreakpointWatcher::XS;
    syncW->setStacked( xs );
    if( !setDocked( xs, Theme::instance()->px( xs ? Effects::SheetWXS : Effects::SheetW ) ) )
        return;
    /* the drawer's tabs need the whole row for their labels: "More"
     * goes up beside the close button */
    if( drawer )
    {
        mainTabW->setCornerWidget( NULL, Qt::TopRightCorner );
        head->insertWidget( 1, moreCorner );
        /* qt-opacity, as stock's window had; docked it is part of the main
         * window, which has its own */
        setWindowOpacity( var_InheritFloat( p_intf, "qt-opacity" ) );
    }
    else
    {
        head->removeWidget( moreCorner );
        mainTabW->setCornerWidget( moreCorner, Qt::TopRightCorner );
    }
    moreCorner->show();
}

void ExtendedDialog::paintSheet( QPainter &p, const QRect &sheet )
{
    /* FxBg is 0.97 opaque: over the panel colour, never over nothing */
    SidePanel::paintSheet( p, sheet );
    p.fillRect( sheet, Theme::instance()->color( Theme::FxBg ) );
}

/* QVLCDialog's keys: Esc and Enter close, Enter on a button presses it
 * (the sheet is no QDialog: its buttons do not take Enter themselves) */
void ExtendedDialog::keyPressEvent( QKeyEvent *e )
{
    switch( e->key() )
    {
    case Qt::Key_Return:
    case Qt::Key_Enter:
    {
        QWidget *focus = QApplication::focusWidget();
        QAbstractButton *button = isAncestorOf( focus )
                                ? qobject_cast<QAbstractButton *>( focus ) : NULL;
        QToolButton *popup = qobject_cast<QToolButton *>( button );
        if( popup && popup->menu() )
            popup->showMenu();
        else if( button )
            button->animateClick();
        else
            hide();
        return;
    }
    case Qt::Key_Escape:
    {
        hide();   /* hideEvent gives the keys back */
        return;
    }
    }
    if( drawer && dockParent->window() )
        /* a window of its own: the player's hotkeys still apply */
        QApplication::sendEvent( dockParent->window(), e );
    else
        QWidget::keyPressEvent( e );
}

void ExtendedDialog::showTab( int i )
{
    mainTabW->setCurrentIndex( i );
    show();
    if( !dock )
    {
        raise();
        activateWindow();
    }
}

int ExtendedDialog::currentTab()
{
    return mainTabW->currentIndex();
}

void ExtendedDialog::showPage( QTabWidget *pages, int page )
{
    mainTabW->setCurrentIndex( pages == audioTab ? AUDIO_TAB : VIDEO_TAB );
    pages->setCurrentIndex( page );
    pages->currentWidget()->setFocus();
}

/* "More" names the sub-page shown, if not the group's first */
void ExtendedDialog::updateMore()
{
    const int tab = currentTab();
    QTabWidget *pages = tab == AUDIO_TAB ? audioTab : tab == VIDEO_TAB ? videoTab : NULL;
    const bool sub = pages && pages->currentIndex() > 0;
    moreButton->setText( sub ? pages->tabText( pages->currentIndex() ) : qtr( "More" ) );
    moreButton->setChecked( sub );
}

void ExtendedDialog::changedItem( int i_status )
{
    if( i_status != END_S ) return;
    syncW->clean();
    videoEffect->clean();
}

void ExtendedDialog::currentTabChanged( int i )
{
    if( i == AUDIO_TAB || i == VIDEO_TAB )
    {
        m_applyButton->setVisible( true );
        m_applyButton->setEnabled( !m_hashConfigs[i].isEmpty() );
    }
    else
        m_applyButton->setVisible( false );
    updateMore();
}

void ExtendedDialog::putAudioConfig( const QString& name, const QVariant value )
{
    m_hashConfigs[AUDIO_TAB].insert( name, value );
    m_applyButton->setEnabled( true );
}

void ExtendedDialog::putVideoConfig( const QString& name, const QVariant value )
{
    m_hashConfigs[VIDEO_TAB].insert( name, value );
    m_applyButton->setEnabled( true );
}

void ExtendedDialog::saveConfig()
{
    assert( currentTab() == AUDIO_TAB || currentTab() == VIDEO_TAB );
    QHash<QString, QVariant> *hashConfig = &m_hashConfigs[currentTab()];

    for( QHash<QString, QVariant>::iterator i = hashConfig->begin();
         i != hashConfig->end(); ++i )
    {
        QVariant &value = i.value();
        switch( static_cast<QMetaType::Type>(value.type()) )
        {
            case QMetaType::QString:
                config_PutPsz( p_intf, qtu(i.key()), qtu(value.toString()) );
                break;
            case QMetaType::Int:
            case QMetaType::Bool:
                config_PutInt( p_intf, qtu(i.key()), value.toInt() ) ;
                break;
            case QMetaType::Double:
            case QMetaType::Float:
                config_PutFloat( p_intf, qtu(i.key()), value.toFloat() ) ;
                break;
            default:
                vlc_assert_unreachable();
        }
    }
    config_SaveConfigFile( p_intf );
    hashConfig->clear();
    m_applyButton->setEnabled( false );
}
