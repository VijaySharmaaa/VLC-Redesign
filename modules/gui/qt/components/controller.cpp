/*****************************************************************************
 * controller.cpp : Controller for the main interface
 ****************************************************************************
 * Copyright (C) 2006-2009 the VideoLAN team
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb@videolan.org>
 *          Ilkka Ollakka <ileoo@videolan.org>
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

#include <vlc_vout.h>                       /* vout_thread_t for FSC */

/* Widgets */
#include "components/controller.hpp"
#include "components/controller_widget.hpp"
#include "components/interface_widgets.hpp"
#include "components/deck_popover.hpp"
#include "components/video_overlays.hpp"                  /* paintDeckGlass */
#include "util/buttons/DeckButtonsLayout.hpp"
#include "util/buttons/BrowseButton.hpp"
#include "util/buttons/RoundButton.hpp"

#include "dialogs_provider.hpp"                     /* Opening Dialogs */
#include "main_interface.hpp"                       /* the mini player */
#include "actions_manager.hpp"                             /* *_ACTION */

#include "util/input_slider.hpp"                         /* SeekSlider */
#include "util/customwidgets.hpp"                       /* qEventToKey */
#include "util/theme.hpp"

#include "adapters/seekpoints.hpp"


#include <QToolButton>
#include <QMenu>
#include <QStyle>
#include <QIconEngine>
#include <QHBoxLayout>
#include <QRegion>
#include <QSignalMapper>
#include <QTimer>
#include <QVector>
#include <QApplication>
#include <QWindow>
#include <QScreen>
#if QT_VERSION < QT_VERSION_CHECK(5, 10, 0)
#include <QDesktopWidget>
#endif

#include <algorithm>                                    /* std::stable_sort */

#ifdef _WIN32
# include <windows.h>                                   /* WM_MOUSEACTIVATE */
#endif

//#define DEBUG_LAYOUT 1

using namespace RedesignTokens;

namespace
{
    class DeckIconEngine : public QIconEngine
    {
    public:
        /* fixedRole: one colour in every state (the record dot's red) */
        DeckIconEngine( const char *_name, bool _onAccent, int _fixedRole = -1 )
            : name( QLatin1String( _name ) ), onAccent( _onAccent ), fixedRole( _fixedRole ) {}

        QPixmap pixmap( const QSize &size, QIcon::Mode mode, QIcon::State state ) Q_DECL_OVERRIDE
        {
            Theme *t = Theme::instance();
            if( !t )
                return QPixmap();
            /* on = accent glyph */
            const Theme::ColorRole role = fixedRole >= 0 ? static_cast<Theme::ColorRole>( fixedRole )
                : onAccent ? Theme::OnAccent
                : state == QIcon::On ? Theme::AccentFocusRing
                : Theme::Text2;
            /* square glyphs, centred in a wider box (the toolbar editor's list) */
            const int side = qMin( size.width(), size.height() );
            const QPixmap pix = t->icon( name, role, QSize( side, side ) ).pixmap( side, side );
            if( mode != QIcon::Disabled && pix.size() == size )
                return pix;
            QPixmap out( size );
            out.fill( Qt::transparent );
            QPainter painter( &out );
            if( mode == QIcon::Disabled )
                painter.setOpacity( Deck::DisabledOpacityPercent / 100. );
            painter.drawPixmap( QRect( QPoint( ( size.width() - side ) / 2, ( size.height() - side ) / 2 ),
                                       QSize( side, side ) ), pix );
            return out;
        }
        void paint( QPainter *p, const QRect &rect, QIcon::Mode mode, QIcon::State state ) Q_DECL_OVERRIDE
        {
            const qreal dpr = p->device()->devicePixelRatioF();
            QPixmap pix = pixmap( rect.size() * dpr, mode, state );
            pix.setDevicePixelRatio( dpr );
            p->drawPixmap( rect, pix );
        }
        QIconEngine *clone() const Q_DECL_OVERRIDE
        {
            return new DeckIconEngine( *this );
        }

    private:
        QString name;
        bool onAccent;
        int fixedRole;
    };

}

QIcon deckIcon( const char *name, bool onAccent )
{
    return QIcon( new DeckIconEngine( name, onAccent ) );
}

/* Tab follows the screen. Focus order is parenting order, and plain
 * buttons are parented only when their group joins the layout, after the
 * special widgets around them (createAndAddWidget). */
static void tabInLayoutOrder( QLayout *layout, QWidget *&previous )
{
    for( int i = 0; i < layout->count(); i++ )
    {
        QLayoutItem *item = layout->itemAt( i );
        QWidget *w = item->widget();
        if( item->layout() )
            tabInLayoutOrder( item->layout(), previous );
        else if( w && w->focusPolicy() == Qt::NoFocus && w->layout() )
            tabInLayoutOrder( w->layout(), previous );  /* volume, advanced row */
        else if( w && ( w->focusPolicy() & Qt::TabFocus ) )
        {
            if( previous )
                QWidget::setTabOrder( previous, w );
            previous = w;
        }
    }
}

/* DESIGN_SPEC 3: open (accent glyph, ink 0.09 fill) while the panel or
 * dialog the button toggles is shown. The click toggles that, so the
 * button only mirrors it: connected after the action, sync undoes the
 * toggle's own check. */
static void followPanel( QAbstractButton *button, int action, QSignalMapper *mapper )
{
    button->setCheckable( true );
    auto sync = [button, action]() {
        const bool shown = THEDP->isPanelShown( action );
        {
            const QSignalBlocker silent( button );
            button->setChecked( shown );
        }
        setStyleProperty( button, "open", shown );
    };
    /* toggled(), not clicked(): a screen reader's toggle emits no clicked() */
    QObject::disconnect( button, &QAbstractButton::clicked, mapper, nullptr );
    QObject::connect( button, &QAbstractButton::toggled, mapper, QOverload<>::of(&QSignalMapper::map) );
    QObject::connect( THEDP, &DialogsProvider::panelShown, button, sync );
    QObject::connect( button, &QAbstractButton::toggled, button, sync );
    sync();
}

/**********************************************************************
 * TEH controls
 **********************************************************************/

/******
 * This is an abstract Toolbar/Controller
 * This has helper to create any toolbar, any buttons and to manage the actions
 *
 *****/
AbstractController::AbstractController( intf_thread_t * _p_i, QWidget *_parent )
                   : QFrame( _parent )
{
    p_intf = _p_i;
    advControls = NULL;
    buttonGroupLayout = NULL;
    moreButton = NULL;

    /* Main action provider */
    toolbarActionsMapper = new QSignalMapper( this );
    connect( toolbarActionsMapper, QSIGNALMAPPER_MAPPEDINT_SIGNAL,
             ActionsManager::getInstance( p_intf  ), &ActionsManager::doAction );
    connect( THEMIM->getIM(), &InputManager::playingStatusChanged, this, &AbstractController::setStatus);

    setSizePolicy( QSizePolicy::MinimumExpanding, QSizePolicy::Fixed );
}

/* Reemit some signals on status Change to activate some buttons */
void AbstractController::setStatus( int status )
{
    bool b_hasInput = THEMIM->getIM()->hasInput();
    /* Activate the interface buttons according to the presence of the input */
    emit inputExists( b_hasInput );

    emit inputPlaying( status == PLAYING_S );

    emit inputIsRecordable( b_hasInput &&
                            var_GetBool( THEMIM->getInput(), "can-record" ) );

    emit inputIsTrickPlayable( b_hasInput &&
                            var_GetBool( THEMIM->getInput(), "can-rewind" ) );
}

void setupDeckButton( intf_thread_t *p_intf, QAbstractButton *aButton )
{
    static QSizePolicy sizePolicy( QSizePolicy::Fixed, QSizePolicy::Fixed );
    sizePolicy.setHorizontalStretch( 0 );
    sizePolicy.setVerticalStretch( 0 );

    const Theme *t = Theme::instance();
    aButton->setSizePolicy( sizePolicy );
    aButton->setFixedSize( QSize( t->metric( Theme::IconButton ), t->metric( Theme::IconButton ) ) );
    aButton->setIconSize( QSize( t->metric( Theme::IconGlyph ), t->metric( Theme::IconGlyph ) ) );
    /* Tab reaches it; Space stays the play/pause hotkey (ButtonKeys) */
    aButton->setFocusPolicy( Qt::TabFocus );
    aButton->setProperty( "role", "deck" );
    /* the tooltip gets the hotkey property's shortcut; Space and Enter are
     * MainInterface's ButtonKeys */
    watchHotkey( p_intf, aButton );
}

/* Open the generic config line for the toolbar, parse it
 * and create the widgets accordingly */
void AbstractController::parseAndCreate( const QString& config,
                                         QBoxLayout *newControlLayout )
{
    QStringList list = config.split( ";",
                                      #if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
                                        Qt::SkipEmptyParts
                                      #else
                                        QString::SkipEmptyParts
                                      #endif
                                    );
    for( int i = 0; i < list.count(); i++ )
    {
        QStringList list2 = list.at( i ).split( "-" );
        if( list2.count() < 1 )
        {
            msg_Warn( p_intf, "Parsing error 1. Please, report this." );
            continue;
        }

        bool ok;
        int i_option = WIDGET_NORMAL;
        buttonType_e i_type = (buttonType_e)list2.at( 0 ).toInt( &ok );
        if( !ok )
        {
            msg_Warn( p_intf, "Parsing error 2. Please, report this." );
            continue;
        }

        if( list2.count() > 1 )
        {
            i_option = list2.at( 1 ).toInt( &ok );
            if( !ok )
            {
                msg_Warn( p_intf, "Parsing error 3. Please, report this." );
                continue;
            }
        }

        createAndAddWidget( newControlLayout, -1, i_type, i_option );
    }

    if( buttonGroupLayout )
    {
        newControlLayout->addLayout( buttonGroupLayout );
        buttonGroupLayout = NULL;
    }
}

void AbstractController::createAndAddWidget( QBoxLayout *controlLayout_,
                                             int i_index,
                                             buttonType_e i_type,
                                             int i_option )
{
    VLC_UNUSED( i_index ); // i_index should only be required for edition

    /* Close the current buttonGroup if we have a special widget or a spacer */
    if( buttonGroupLayout && i_type > BUTTON_MAX )
    {
        controlLayout_->addLayout( buttonGroupLayout );
        buttonGroupLayout = NULL;
    }

    /* Special case for SPACERS, who aren't QWidgets */
    if( i_type == WIDGET_SPACER )
    {
        controlLayout_->addSpacing( 12 );
    }
    else if(  i_type == WIDGET_SPACER_EXTEND )
    {
        controlLayout_->addStretch( 12 );
    }
    else
    {
        /* Create the widget */
        QWidget *widg = createWidget( i_type, i_option );
        if( !widg ) return;

        /* The items a narrow deck moves to its More menu (fitDeck), the
         * lowest rank first: the expert row, the expert controls, then
         * DESIGN_SPEC 3's "*" items. Stop stays at every width (the
         * owner's I1 decision) */
        static const buttonType_e dropOrder[] = {
            ADVANCED_CONTROLLER, FRAME_BUTTON, ATOB_BUTTON, SNAPSHOT_BUTTON,
            ASPECT_RATIO_COMBOBOX, RECORD_BUTTON, SPEED_LABEL, MINIPLAYER_BUTTON,
            RANDOM_BUTTON, LOOP_BUTTON, FULLSCREEN_BUTTON };
        for( size_t i = 0; i < sizeof( dropOrder ) / sizeof( *dropOrder ); i++ )
            if( dropOrder[i] == i_type )
                widg->setProperty( "deckRank", (int)i + 1 );

        /* Buttons */
        if( i_type < BUTTON_MAX )
        {
            if( !buttonGroupLayout )
            {
                buttonGroupLayout = new QHBoxLayout;
                buttonGroupLayout->setSpacing( Theme::instance()->px( Deck::Gap ) );
            }
            buttonGroupLayout->addWidget( widg );
        }
        else /* Special widgets */
        {
            controlLayout_->addWidget( widg );
        }
    }
}

#define BUTTON_SET_BAR( a_button ) \
    a_button->setToolTip( qtr( tooltipL[button] ) ); \
    a_button->setAccessibleName( qtr( nameL[button] ) ); \
    a_button->setProperty( "hotkey", QByteArray( hotkeyL[button] ) ); \
    a_button->setIcon( deckIcon( deckIconL[button] ) );
#define BUTTON_SET_BAR2( button, image, tooltip ) \
    button->setToolTip( tooltip );          \
    button->setAccessibleName( tooltip );   \
    button->setIcon( deckIcon( RedesignIcons::image ) );

#define ENABLE_ON_VIDEO( a ) \
    connect( THEMIM->getIM(), &InputManager::voutChanged, a, &QToolButton::setEnabled ); \
    a->setEnabled( THEMIM->getIM()->hasVideo() ); /* TODO: is this necessary? when input is started before the interface? */

#define ENABLE_ON_INPUT( a ) \
    connect( this, &AbstractController::inputExists, a, &QToolButton::setEnabled ); \
    a->setEnabled( THEMIM->getIM()->hasInput() ); /* TODO: is this necessary? when input is started before the interface? */

#define NORMAL_BUTTON( name )                           \
    QToolButton * name ## Button = new QToolButton;     \
    setupButton( name ## Button );                      \
    connect( name ## Button, &QToolButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) ); \
    toolbarActionsMapper->setMapping( name ## Button, name ## _ACTION ); \
    BUTTON_SET_BAR( name ## Button );                   \
    widget = name ## Button;

QWidget *AbstractController::createWidget( buttonType_e button, int options )
{
    bool b_flat  = options & WIDGET_FLAT;
    bool b_big   = options & WIDGET_BIG;
    bool b_shiny = options & WIDGET_SHINY;
    bool b_special = false;

    QWidget *widget = NULL;
    switch( button )
    {
    case PLAY_BUTTON: {
        PlayButton *playButton = new PlayButton;
        setupButton( playButton );
        BUTTON_SET_BAR(  playButton );
        connect( playButton, &PlayButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( playButton, PLAY_ACTION );
        connect( this, &AbstractController::inputPlaying, playButton, &PlayButton::updateButtonIcons );
        playButton->updateButtonIcons( THEMIM->getIM()->playingStatus() == PLAYING_S );
        widget = playButton;
        }
        break;
    case STOP_BUTTON:{
        NORMAL_BUTTON( STOP );
        }
        break;
    case OPEN_BUTTON:{
        NORMAL_BUTTON( OPEN );
        }
        break;
    case OPEN_SUB_BUTTON:{
        NORMAL_BUTTON( OPEN_SUB );
        }
        break;
    case PREVIOUS_BUTTON:{
        NORMAL_BUTTON( PREVIOUS );
        }
        break;
    case NEXT_BUTTON: {
        NORMAL_BUTTON( NEXT );
        }
        break;
    case SLOWER_BUTTON:{
        NORMAL_BUTTON( SLOWER );
        ENABLE_ON_INPUT( SLOWERButton );
        }
        break;
    case FASTER_BUTTON:{
        NORMAL_BUTTON( FASTER );
        ENABLE_ON_INPUT( FASTERButton );
        }
        break;
    case PREV_SLOW_BUTTON:{
        QToolButtonExt *but = new QToolButtonExt;
        setupButton( but );
        BUTTON_SET_BAR( but );
        connect( but, &QToolButtonExt::shortClicked, THEMIM, &MainInputManager::prev );
        connect( but, &QToolButtonExt::longClicked, THEAM, &ActionsManager::skipBackward );
        widget = but;
        }
        break;
    case NEXT_FAST_BUTTON:{
        QToolButtonExt *but = new QToolButtonExt;
        setupButton( but );
        BUTTON_SET_BAR( but );
        connect( but, &QToolButtonExt::shortClicked, THEMIM, &MainInputManager::next );
        connect( but, &QToolButtonExt::longClicked, THEAM, &ActionsManager::skipForward );
        widget = but;
        }
        break;
    case FRAME_BUTTON: {
        NORMAL_BUTTON( FRAME );
        ENABLE_ON_VIDEO( FRAMEButton );
        }
        break;
    case FULLSCREEN_BUTTON:
    case DEFULLSCREEN_BUTTON:
        {
        NORMAL_BUTTON( FULLSCREEN );
        ENABLE_ON_VIDEO( FULLSCREENButton );
        }
        break;
    case FULLWIDTH_BUTTON: {
            NORMAL_BUTTON( FULLWIDTH );
        }
        break;
    case EXTENDED_BUTTON:{
        NORMAL_BUTTON( EXTENDED );
        followPanel( EXTENDEDButton, EXTENDED_ACTION, toolbarActionsMapper );
        }
        break;
    case PLAYLIST_BUTTON:{
        NORMAL_BUTTON( PLAYLIST );
        followPanel( PLAYLISTButton, PLAYLIST_ACTION, toolbarActionsMapper );
        }
        break;
    case SNAPSHOT_BUTTON:{
        NORMAL_BUTTON( SNAPSHOT );
        ENABLE_ON_VIDEO( SNAPSHOTButton );
        }
        break;
    case RECORD_BUTTON:{
        QToolButton *recordButton = new QToolButton;
        setupButton( recordButton );
        recordButton->setCheckable( true );
        connect( recordButton, &QToolButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( recordButton, RECORD_ACTION );
        connect( THEMIM->getIM(), &InputManager::recordingStateChanged, recordButton, &QToolButton::setChecked );
        BUTTON_SET_BAR(  recordButton );
        /* the design's red dot; recording fills the button (theme.cpp) */
        recordButton->setIcon( QIcon( new DeckIconEngine( deckIconL[button], false, Theme::Error ) ) );
        recordButton->setProperty( "record", true );
        ENABLE_ON_INPUT( recordButton );
        widget = recordButton;
        }
        break;
    case ATOB_BUTTON: {
        AtoB_Button *ABButton = new AtoB_Button;
        setupButton( ABButton );
        /* Shift+L is the main window's (MainInterface): it works with the
         * deck hidden; hotkeyL keeps it in the tooltip */
        ABButton->setCheckable( true );
        BUTTON_SET_BAR( ABButton );
        /* an icon as the other deck buttons, accent while a point is set */
        ENABLE_ON_INPUT( ABButton );
        connect( ABButton, &AtoB_Button::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( ABButton, ATOB_ACTION );
        connect( THEMIM->getIM(), &InputManager::AtoBchanged, ABButton, &AtoB_Button::updateButtonIcons );
        widget = ABButton;
        }
        break;
    case INPUT_SLIDER: {
        SeekSlider *slider = new SeekSlider( p_intf, Qt::Horizontal, NULL, !b_shiny );
        SeekPoints *chapters = new SeekPoints( this, p_intf );
        connect( THEMIM->getIM(), &InputManager::chapterChanged, chapters, &SeekPoints::update );
        slider->setChapters( chapters );

        /* Update the position when the IM has changed */
        connect( THEMIM->getIM(), &InputManager::positionUpdated,
                slider, &SeekSlider::setPosition );
        /* And update the IM, when the position has changed */
        connect( slider, &SeekSlider::sliderDragged,
                 THEMIM->getIM(), &InputManager::sliderUpdate );
        connect( THEMIM->getIM(), &InputManager::cachingChanged,
                 slider, &SeekSlider::updateBuffering );
        /* Give hint to disable slider's interactivity when useless */
        connect( THEMIM->getIM(), &InputManager::inputCanSeek,
                 slider, &SeekSlider::setSeekable );
        widget = slider;
        }
        break;
    case MENU_BUTTONS:
        widget = discFrame();
        break;
    case TELETEXT_BUTTONS:
        widget = telexFrame();
        widget->hide();
        break;
    case VOLUME_SPECIAL:
        b_special = true;
    case VOLUME:
        {
            widget = new SoundWidget( this, p_intf, b_shiny, b_special );
        }
        break;
    case TIME_LABEL:
        {
            TimeLabel *timeLabel = new TimeLabel( p_intf );
            widget = timeLabel;
        }
        break;
    case SPLITTER:
        {
            const Theme *t = Theme::instance();
            QFrame *line = new QFrame;
            line->setProperty( "role", "deckSeparator" );
            line->setFixedSize( Size::Hairline + 2 * t->px( Deck::SeparatorMargin ),
                                t->px( Deck::SeparatorH ) );
            widget = line;
        }
        break;
    case ADVANCED_CONTROLLER:
        if( qobject_cast<AdvControlsWidget *>(this) == NULL )
        {
            advControls = new AdvControlsWidget( p_intf, this );
            widget = advControls;
        }
        break;
    case REVERSE_BUTTON:{
        QToolButton *reverseButton = new QToolButton;
        setupButton( reverseButton );
        connect( reverseButton, &QToolButton::clicked, THEMIM->getIM(), &InputManager::reverse);
        BUTTON_SET_BAR(  reverseButton );
        reverseButton->setCheckable( true );
        /* You should, of COURSE change this to the correct event,
           when/if we have one, that tells us if trickplay is possible . */
        connect( this, &AbstractController::inputIsTrickPlayable, reverseButton, &QToolButton::setVisible );
        reverseButton->setVisible( false );
        widget = reverseButton;
        }
        break;
    case SKIP_BACK_BUTTON: {
        NORMAL_BUTTON( SKIP_BACK );
        ENABLE_ON_INPUT( SKIP_BACKButton );
        }
        break;
    case SKIP_FW_BUTTON: {
        NORMAL_BUTTON( SKIP_FW );
        ENABLE_ON_INPUT( SKIP_FWButton );
        }
        break;
    case QUIT_BUTTON: {
        NORMAL_BUTTON( QUIT );
        }
        break;
    case RANDOM_BUTTON: {
        NORMAL_BUTTON( RANDOM );
        RANDOMButton->setCheckable( true );
        RANDOMButton->setChecked( var_GetBool( THEPL, "random" ) );
        connect( THEMIM, &MainInputManager::randomChanged, RANDOMButton, &QToolButton::setChecked );
        }
        break;
    case LOOP_BUTTON:{
        LoopButton *loopButton = new LoopButton;
        setupButton( loopButton );
        loopButton->setToolTip( qtr( "Click to toggle between loop all, loop one and no loop") );
        loopButton->setAccessibleName( qtr( nameL[button] ) );
        loopButton->setProperty( "hotkey", QByteArray( hotkeyL[button] ) );
        loopButton->setCheckable( true );
        {
            int i_state = NORMAL;
            if( var_GetBool( THEPL, "loop" ) )   i_state = REPEAT_ALL;
            if( var_GetBool( THEPL, "repeat" ) ) i_state = REPEAT_ONE;
            loopButton->updateButtonIcons( i_state );
        }

        connect( THEMIM, &MainInputManager::repeatLoopChanged, loopButton, &LoopButton::updateButtonIcons );
        connect( loopButton, &LoopButton::clicked, THEMIM, &MainInputManager::loopRepeatLoopStatus );
        widget = loopButton;
        }
        break;
    case INFO_BUTTON: {
        NORMAL_BUTTON( INFO );
        }
        break;
    case PLAYBACK_BUTTONS:{
        widget = new QWidget;
        DeckButtonsLayout *layout = new DeckButtonsLayout( widget );
        BrowseButton *prev = new BrowseButton( widget, BrowseButton::Backward );
        BrowseButton *next = new BrowseButton( widget );
        RoundButton *play = new RoundButton( widget );
        layout->setBackwardButton( prev );
        layout->setForwardButton( next );
        layout->setRoundButton( play );
        connect( prev, &BrowseButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( prev, PREVIOUS_ACTION );
        connect( next, &BrowseButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( next, NEXT_ACTION );
        connect( play, &BrowseButton::clicked, toolbarActionsMapper, QOverload<>::of(&QSignalMapper::map) );
        toolbarActionsMapper->setMapping( play, PLAY_ACTION );
        }
        break;
    case ASPECT_RATIO_COMBOBOX:
        {
            AspectRatioBadge *aspect = new AspectRatioBadge( p_intf );
            setupButton( aspect );
            widget = aspect;
        }
        break;
    case SPEED_LABEL:
        {
            SpeedLabel *speedLabel = new SpeedLabel( p_intf, this );
            speedLabel->setFixedHeight( Theme::instance()->metric( Theme::IconButton ) );
            speedLabel->setFocusPolicy( Qt::TabFocus );
            widget = speedLabel;
        }
        break;
    case TIME_LABEL_ELAPSED:
    case TIME_LABEL_REMAINING:
        {
            TimeLabel *timeLabel = new TimeLabel( p_intf, button == TIME_LABEL_ELAPSED
                                                  ? TimeLabel::Elapsed : TimeLabel::Remaining );
            timeLabel->setProperty( "role", "deckTime" );
            timeLabel->setFont( Theme::instance()->font( Theme::Meta ) );
            if( button == TIME_LABEL_ELAPSED )
                timeLabel->setAlignment( Qt::AlignLeft | Qt::AlignVCenter );
            widget = timeLabel;
        }
        break;
    case TRACKS_BUTTON: {
        QToolButton *tracksButton = new QToolButton;
        setupButton( tracksButton );
        BUTTON_SET_BAR( tracksButton );
        /* on while a subtitle track shows (SCREEN_INVENTORY 1.3.3) */
        tracksButton->setCheckable( true );
        tracksButton->setProperty( "tracks", true );   /* addMoreEntry */
        ENABLE_ON_INPUT( tracksButton );
        intf_thread_t *intf = p_intf;
        /* our own state changes are silent: toggled() is then the user's,
         * a click or a screen reader's toggle (which emits no clicked()) */
        auto sync = [intf, tracksButton]() {
            /* open: the accent stays while a track is picked in it */
            if( tracksButton->property( "open" ).toBool() )
                return;
            input_thread_t *p_input = MainInputManager::getInstance( intf )->getInput();
            const QSignalBlocker silent( tracksButton );
            tracksButton->setChecked( p_input && var_GetInteger( p_input, "spu-es" ) >= 0 );
        };
        connect( THEMIM->getIM(), &InputManager::esChanged, tracksButton, sync );
        connect( THEMIM, &MainInputManager::inputChanged, tracksButton, sync );
        sync();
        connect( tracksButton, &QToolButton::toggled, tracksButton, [intf, tracksButton, sync]() {
            {
                const QSignalBlocker silent( tracksButton );
                tracksButton->setChecked( true );  /* open: accent glyph */
            }
            QWidget *popover = showTracksPopover( intf, tracksButton );
            if( popover )
                connect( popover, &QObject::destroyed, tracksButton, sync );
            else
                sync();
        } );
        widget = tracksButton;
        }
        break;
    case MINIPLAYER_BUTTON: {
        QToolButton *miniButton = new QToolButton;
        setupButton( miniButton );
        BUTTON_SET_BAR( miniButton );
        /* the main window owns the mini player (not an ActionsManager action) */
        intf_thread_t *intf = p_intf;
        connect( miniButton, &QToolButton::clicked, miniButton, [intf]() {
            if( intf->p_sys->p_mi )
                QMetaObject::invokeMethod( intf->p_sys->p_mi, "toggleMiniPlayer" );
        } );
        widget = miniButton;
        }
        break;
    default:
        msg_Warn( p_intf, "This should not happen %i", button );
        break;
    }

    /* Customize Buttons */
    if( b_flat || b_big )
    {
        QFrame *frame = qobject_cast<QFrame *>(widget);
        if( frame )
        {
            QList<QToolButton *> allTButtons = frame->findChildren<QToolButton *>();
            for( int i = 0; i < allTButtons.count(); i++ )
                applyAttributes( allTButtons[i], b_flat, b_big );
        }
        else
        {
            QToolButton *tmpButton = qobject_cast<QToolButton *>(widget);
            if( tmpButton )
                applyAttributes( tmpButton, b_flat, b_big );
        }
    }
    return widget;
}
#undef NORMAL_BUTTON

void AbstractController::applyAttributes( QToolButton *tmpButton, bool b_flat, bool b_big )
{
    if( tmpButton )
    {
        if( b_flat )
            tmpButton->setAutoRaise( b_flat );
        if( b_big )
        {
            const Theme *t = Theme::instance();
            const int size = t->metric( Theme::PlayDeck ), glyph = t->px( Deck::PlayGlyph );
            tmpButton->setFixedSize( QSize( size, size ) );
            tmpButton->setIconSize( QSize( glyph, glyph ) );
            PlayButton *play = qobject_cast<PlayButton *>( tmpButton );
            if( play )
                play->setRound( true );
        }
    }
}

QFrame *AbstractController::discFrame()
{
    /** Disc and Menus handling */
    QFrame *discFrame = new QFrame( this );

    QHBoxLayout *discLayout = new QHBoxLayout( discFrame );
    discLayout->setSpacing( 0 ); discLayout->setContentsMargins( 0, 0, 0, 0 );


    QFrame *chapFrame = new QFrame( discFrame );
    QHBoxLayout *chapLayout = new QHBoxLayout( chapFrame );
    chapLayout->setSpacing( 0 ); chapLayout->setContentsMargins( 0, 0, 0, 0 );

    QToolButton *prevSectionButton = new QToolButton( chapFrame );
    setupButton( prevSectionButton );
    BUTTON_SET_BAR2( prevSectionButton, IconPrevSection,
            qtr("Previous Chapter/Title" ) );
    chapLayout->addWidget( prevSectionButton );

    QToolButton *nextSectionButton = new QToolButton( chapFrame );
    setupButton( nextSectionButton );
    BUTTON_SET_BAR2( nextSectionButton, IconNextSection,
            qtr("Next Chapter/Title" ) );
    chapLayout->addWidget( nextSectionButton );

    discLayout->addWidget( chapFrame );
    chapFrame->hide();

    QFrame *menuFrame = new QFrame( discFrame );
    QHBoxLayout *menuLayout = new QHBoxLayout( menuFrame );
    menuLayout->setSpacing( 0 ); menuLayout->setContentsMargins( 0, 0, 0, 0 );

    QToolButton *menuButton = new QToolButton( menuFrame );
    setupButton( menuButton );
    menuLayout->addWidget( menuButton );
    BUTTON_SET_BAR2( menuButton, IconDiscMenu, qtr( "Menu" ) );

    discLayout->addWidget( menuFrame );
    menuFrame->hide();

    /* Change the navigation button display when the IM
       navigation changes */
    connect( THEMIM->getIM(), &InputManager::chapterChanged, chapFrame, &QFrame::setVisible );
    connect( THEMIM->getIM(), &InputManager::titleChanged, menuFrame, &QFrame::setVisible );
    /* Changes the IM navigation when triggered on the nav buttons */
    connect( prevSectionButton, &QToolButton::clicked, THEMIM->getIM(), &InputManager::sectionPrev );
    connect( nextSectionButton, &QToolButton::clicked, THEMIM->getIM(), &InputManager::sectionNext );
    connect( menuButton, &QToolButton::clicked, THEMIM->getIM(), &InputManager::sectionMenu );

    return discFrame;
}

QFrame *AbstractController::telexFrame()
{
    /**
     * Telextext QFrame
     **/
    QFrame *telexFrame = new QFrame( this );
    QHBoxLayout *telexLayout = new QHBoxLayout( telexFrame );
    telexLayout->setSpacing( 0 ); telexLayout->setContentsMargins( 0, 0, 0, 0 );
    connect( THEMIM->getIM(), &InputManager::teletextPossible,
             telexFrame, &QFrame::setVisible );

    /* On/Off button */
    QToolButton *telexOn = new QToolButton;
    setupButton( telexOn );
    BUTTON_SET_BAR2( telexOn, IconTeletext, qtr( "Teletext Activation" ) );
    telexOn->setEnabled( false );
    telexOn->setCheckable( true );

    telexLayout->addWidget( telexOn );

    /* Teletext Activation and set */
    connect( telexOn, &QToolButton::clicked, THEMIM->getIM(), &InputManager::activateTeletext );
    connect( THEMIM->getIM(), &InputManager::teletextPossible, telexOn, &QToolButton::setEnabled );

    /* Transparency button */
    QToolButton *telexTransparent = new QToolButton;
    setupButton( telexTransparent );
    BUTTON_SET_BAR2( telexTransparent, IconTeletextTransparent,
                     qtr( "Toggle Transparency" ) );
    telexTransparent->setEnabled( false );
    telexTransparent->setCheckable( true );
    telexLayout->addWidget( telexTransparent );

    /* Transparency change and set */
    connect( telexTransparent, &QToolButton::clicked, THEMIM->getIM(), &InputManager::telexSetTransparency );
    connect( THEMIM->getIM(), &InputManager::teletextTransparencyActivated, telexTransparent, &QToolButton::setChecked );


    /* Page setting */
    QSpinBox *telexPage = new QSpinBox( telexFrame );
    telexPage->setRange( 100, 899 );
    telexPage->setValue( 100 );
    telexPage->setAccelerated( true );
    telexPage->setWrapping( true );
    telexPage->setAlignment( Qt::AlignRight );
    telexPage->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Minimum );
    telexPage->setEnabled( false );
    telexLayout->addWidget( telexPage );

    /* Contextual & Index Buttons */
    QSignalMapper *contextButtonMapper = new QSignalMapper( this );
    QToolButton *contextButton = NULL;
    int i_iconminsize = __MAX( 16, telexOn->minimumHeight() );

#if HAS_QT56
    qreal f_ratio = QApplication::primaryScreen()->devicePixelRatio();
    QPixmap iconPixmap( i_iconminsize * f_ratio, i_iconminsize * f_ratio );
#else
    QPixmap iconPixmap( i_iconminsize, i_iconminsize );
#endif

    iconPixmap.fill( Qt::transparent );
    QPainter iconPixmapPainter( &iconPixmap );
    QLinearGradient iconPixmapPainterGradient( iconPixmap.rect().center() / 2,
                                               iconPixmap.rect().center() );

#define CREATE_CONTEXT_BUTTON(color, key) \
    iconPixmapPainterGradient.setColorAt( 0, QColor( color ).lighter(150) );\
    iconPixmapPainterGradient.setColorAt( 1.0, QColor( color ) );\
    iconPixmapPainter.setBrush( iconPixmapPainterGradient );\
    iconPixmapPainter.drawEllipse( iconPixmap.rect().adjusted( 4, 4, -5, -5 ) );\
    contextButton = new QToolButton();\
    setupButton( contextButton );\
    contextButton->setIcon( iconPixmap );\
    contextButton->setEnabled( false );\
    contextButtonMapper->setMapping( contextButton, key << 16 );\
    connect( contextButton, &QToolButton::clicked, contextButtonMapper, QOverload<>::of(&QSignalMapper::map) );\
    connect( contextButtonMapper, QSIGNALMAPPER_MAPPEDINT_SIGNAL, THEMIM->getIM(), &InputManager::telexSetPage );\
    connect( THEMIM->getIM(), &InputManager::teletextActivated, contextButton, &QToolButton::setEnabled );\
    telexLayout->addWidget( contextButton )

    CREATE_CONTEXT_BUTTON("grey", 'i'); /* index */
    CREATE_CONTEXT_BUTTON("red", 'r');
    CREATE_CONTEXT_BUTTON("green", 'g');
    CREATE_CONTEXT_BUTTON("yellow", 'y');
    CREATE_CONTEXT_BUTTON("blue", 'b');

#undef CREATE_CONTEXT_BUTTON

    /* Page change and set */
    connect( telexPage, QOverload<int>::of(&QSpinBox::valueChanged), THEMIM->getIM(), &InputManager::telexSetPage );
    connect( THEMIM->getIM(), &InputManager::newTelexPageSet, telexPage, &QSpinBox::setValue );

    connect( THEMIM->getIM(), &InputManager::teletextActivated, telexPage, &QSpinBox::setEnabled);
    connect( THEMIM->getIM(), &InputManager::teletextActivated, telexTransparent, &QToolButton::setEnabled );
    connect( THEMIM->getIM(), &InputManager::teletextActivated, telexOn, &QToolButton::setChecked );
    return telexFrame;
}
#undef BUTTON_SET_BAR
#undef BUTTON_SET_BAR2
#undef ENABLE_ON_VIDEO
#undef ENABLE_ON_INPUT

/* the deck's widgets in the order on screen */
static void deckWidgets( QLayout *layout, QList<QWidget *> &out )
{
    for( int i = 0; i < layout->count(); i++ )
    {
        QLayoutItem *item = layout->itemAt( i );
        if( item->layout() )
            deckWidgets( item->layout(), out );
        else if( item->widget() )
            out << item->widget();
    }
}

QList<QWidget *> AbstractController::rankedItems() const
{
    QList<QWidget *> all, items;
    deckWidgets( layout(), all );
    /* not one its owner hid (the Advanced Controls toggle) */
    foreach( QWidget *w, all )
        if( w->property( "deckRank" ).toInt() > 0
            && ( !w->isHidden() || w->property( "deckDropped" ).toBool() ) )
            items << w;
    std::stable_sort( items.begin(), items.end(), []( QWidget *a, QWidget *b ) {
        return a->property( "deckRank" ).toInt() < b->property( "deckRank" ).toInt();
    } );
    return items;
}

void AbstractController::addMoreButton( QBoxLayout *row )
{
    moreButton = new QToolButton;
    setupButton( moreButton );
    moreButton->setIcon( deckIcon( RedesignIcons::IconMore ) );
    moreButton->setAccessibleName( qtr( "More" ) );
    moreButton->setToolTip( qtr( "More controls" ) );
    /* opened from clicked, so Space and Enter (ButtonKeys) open it too */
    QMenu *menu = new QMenu( moreButton );
    connect( moreButton, &QToolButton::clicked, this, [this, menu]() {
        buildMoreMenu( menu );
        menu->exec( popupPos( moreButton, menu->sizeHint() ) );
    } );
    moreButton->hide();
    row->addWidget( moreButton );
}

/* the space an item takes beside its neighbours: the spacing of the layout
 * holding it (a button group's gap, row 1's none), -1 when not found */
static int itemGap( QLayout *layout, QWidget *w )
{
    if( layout->indexOf( w ) >= 0 )
        return qMax( layout->spacing(), 0 );
    for( int i = 0; i < layout->count(); i++ )
    {
        QLayout *sub = layout->itemAt( i )->layout();
        const int gap = sub ? itemGap( sub, w ) : -1;
        if( gap >= 0 )
            return gap;
    }
    return -1;
}

/* the deck's rows: a column of row layouts (the deck, the immersive bar's
 * seek row and deck), or one row */
static QList<QLayout *> deckRows( QLayout *top )
{
    QList<QLayout *> rows;
    QBoxLayout *column = qobject_cast<QBoxLayout *>( top );
    if( column && column->direction() == QBoxLayout::TopToBottom )
    {
        for( int i = 0; i < column->count(); i++ )
            if( column->itemAt( i )->layout() )
                rows << column->itemAt( i )->layout();
    }
    if( rows.isEmpty() )
        rows << top;
    return rows;
}

void AbstractController::fitDeck( int room )
{
    if( !moreButton )
        return;
    /* a hide refreshes the top layout's hint only, not its rows' (the
     * button groups): activate, or the widths read here are stale */
    layout()->activate();
    const int moreWidth = moreButton->width() + qMax( itemGap( layout(), moreButton ), 0 );
    const QList<QWidget *> items = rankedItems();
    const QList<QLayout *> rows = deckRows( layout() );
    if( rows.first() != layout() )
    {
        const QMargins pad = layout()->contentsMargins();
        room -= pad.left() + pad.right();
    }
    /* each row's width with every item shown and no More button */
    QVector<int> width( rows.count() ), rowOf( items.count() );
    int moreRow = 0;
    for( int r = 0; r < rows.count(); r++ )
    {
        QList<QWidget *> row;
        deckWidgets( rows.at( r ), row );
        width[r] = rows.at( r )->sizeHint().width();
        if( row.contains( moreButton ) )
        {
            moreRow = r;
            if( !moreButton->isHidden() )
                width[r] -= moreWidth;
        }
        for( int i = 0; i < items.count(); i++ )
            if( row.contains( items.at( i ) ) )
            {
                rowOf[i] = r;
                if( items.at( i )->isHidden() )
                    width[r] += items.at( i )->sizeHint().width()
                                + itemGap( rows.at( r ), items.at( i ) );
            }
    }
    /* drop the lowest ranks of each row too wide, until it (and More, in
     * its row) fits; again while a drop brings More to a row that fit */
    QVector<bool> drop( items.count(), false );
    int dropped = 0;
    for( bool changed = true; changed; )
    {
        changed = false;
        for( int i = 0; i < items.count(); i++ )
        {
            const int r = rowOf[i];
            const bool more = r == moreRow && ( dropped > 0 || width[r] > room );
            if( drop[i] || width[r] + ( more ? moreWidth : 0 ) <= room )
                continue;
            drop[i] = true;
            dropped++;
            changed = true;
            width[r] -= items.at( i )->sizeHint().width() + itemGap( rows.at( r ), items.at( i ) );
        }
    }
    for( int i = 0; i < items.count(); i++ )
    {
        QWidget *w = items.at( i );
        w->setProperty( "deckDropped", drop[i] );
        if( w->isHidden() != drop[i] )
            w->setVisible( !drop[i] );
    }
    if( moreButton->isHidden() != ( dropped == 0 ) )
        moreButton->setVisible( dropped > 0 );
    layout()->activate();   /* fresh hints for compactWidth */
}

/* One entry for a deck button: its name, shortcut or value, state and
 * click; the aspect ratio badge brings its own choices */
static void addMoreEntry( intf_thread_t *p_intf, QMenu *menu, QWidget *item,
                          QToolButton *more )
{
    QAbstractButton *button = qobject_cast<QAbstractButton *>( item );
    if( !button || ( button->isHidden() && !button->property( "deckDropped" ).toBool() ) )
        return;     /* separators; reverse while it cannot play backwards */
    QString key = hotkeyText( p_intf, button->property( "hotkey" ).toByteArray().constData() );
    AspectRatioBadge *aspect = qobject_cast<AspectRatioBadge *>( button );
    if( key.isEmpty() && ( aspect || qobject_cast<SpeedLabel *>( button ) ) )
        key = button->text();   /* the aspect ratio, the rate */
    QAction *action = menu->addAction( button->icon(), key.isEmpty() ? button->accessibleName()
                                       : button->accessibleName() + '\t' + key );
    action->setEnabled( button->isEnabled() );
    if( aspect )
        action->setMenu( aspect->ratios() );
    else if( qobject_cast<SpeedLabel *>( button ) )
        /* their popovers point at the button on screen: More */
        QObject::connect( action, &QAction::triggered, more,
                          [p_intf, more]() { showSpeedPopover( p_intf, more ); } );
    else if( button->property( "tracks" ).toBool() )
        QObject::connect( action, &QAction::triggered, more,
                          [p_intf, more]() { showTracksPopover( p_intf, more ); } );
    else
    {
        action->setCheckable( button->isCheckable() );
        action->setChecked( button->isChecked() );
        QObject::connect( action, &QAction::triggered, button, &QAbstractButton::click );
    }
}

/* the dropped items in the order on screen; the expert row's one by one */
void AbstractController::buildMoreMenu( QMenu *menu )
{
    menu->clear();
    QList<QWidget *> all;
    deckWidgets( layout(), all );
    foreach( QWidget *w, all )
    {
        if( !w->property( "deckDropped" ).toBool() )
            continue;
        QList<QWidget *> row;
        if( w == advControls )
            deckWidgets( advControls->layout(), row );
        else
            row << w;
        foreach( QWidget *item, row )
            addMoreEntry( p_intf, menu, item, moreButton );
    }
}

#include <QHBoxLayout>
/*****************************
 * DA Control Widget !
 *****************************/
ControlsWidget::ControlsWidget( intf_thread_t *_p_i,
                                bool b_advControls,
                                QWidget *_parent ) :
                                AbstractController( _p_i, _parent )
{
    RTL_UNAFFECTED_WIDGET
    /* shrinks to minimumSizeHint, not to its full width */
    setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
    /* advanced Controls handling */
    b_advancedVisible = b_advControls;
#ifdef DEBUG_LAYOUT
    setStyleSheet( "background: red ");
#endif
    const Theme *t = Theme::instance();
    controlLayout = new QVBoxLayout( this );
    controlLayout->setContentsMargins( t->px( Deck::PadX ), t->px( Deck::RowGap ),
                                       t->px( Deck::PadX ), t->px( Deck::PadBottom ) );
    controlLayout->setSpacing( 0 );
    QHBoxLayout *controlLayout1 = new QHBoxLayout;
    controlLayout1->setSpacing( 0 ); controlLayout1->setContentsMargins( 0, 0, 0, 0 );

    QString line1 = getSettings()->value( "MainWindow/MainToolbar1", MAIN_TB1_DEFAULT )
                                        .toString();
    parseAndCreate( line1, controlLayout1 );

    QHBoxLayout *controlLayout2 = new QHBoxLayout;
    controlLayout2->setSpacing( t->px( Deck::Gap ) );
    controlLayout2->setContentsMargins( 0, 0, 0, 0 );
    QString line2 = getSettings()->value( "MainWindow/MainToolbar2", MAIN_TB2_DEFAULT )
                                        .toString();
    parseAndCreate( line2, controlLayout2 );
    addMoreButton( controlLayout2 );

    if( !b_advancedVisible && advControls ) advControls->hide();

    controlLayout->addLayout( controlLayout1 );
    controlLayout->addLayout( controlLayout2 );
    QWidget *previous = NULL;
    tabInLayoutOrder( controlLayout, previous );
}

int ControlsWidget::compactWidth() const
{
    /* the hint, not the minimum: below it the volume squeezes its label;
     * the widest row with all its ranked items in More */
    const QList<QWidget *> items = rankedItems();
    int width = 0;
    foreach( QLayout *rowLayout, deckRows( layout() ) )
    {
        QList<QWidget *> row;
        deckWidgets( rowLayout, row );
        int rowWidth = rowLayout->sizeHint().width();
        foreach( QWidget *w, items )
            if( !w->isHidden() && row.contains( w ) )
                rowWidth -= w->sizeHint().width() + itemGap( rowLayout, w );
        if( !items.isEmpty() && moreButton->isHidden() && row.contains( moreButton ) )
            rowWidth += moreButton->width() + itemGap( rowLayout, moreButton );
        width = qMax( width, rowWidth );
    }
    const QMargins pad = layout()->contentsMargins();
    return width + pad.left() + pad.right();
}

QSize ControlsWidget::minimumSizeHint() const
{
    return QSize( compactWidth(), AbstractController::minimumSizeHint().height() );
}

void ControlsWidget::resizeEvent( QResizeEvent *e )
{
    AbstractController::resizeEvent( e );
    fitDeck( width() );
}

/* and when its content changes width (the expert row, the aspect badge) */
bool ControlsWidget::event( QEvent *e )
{
    if( e->type() == QEvent::LayoutRequest )
        fitDeck( width() );
    return AbstractController::event( e );
}

bool ControlsWidget::advancedAvailable()
{
    return advControls != nullptr;
}

void ControlsWidget::toggleAdvanced()
{
    if( !advControls ) return;

    advControls->setVisible( !b_advancedVisible );
    /* its own state now: fitDeck takes it again only while it shows */
    advControls->setProperty( "deckDropped", false );
    /* now: the caller's window minimum reads compactWidth's row hints */
    fitDeck( width() );
    b_advancedVisible = !b_advancedVisible;
    emit advancedControlsToggled( b_advancedVisible );
}

AdvControlsWidget::AdvControlsWidget( intf_thread_t *_p_i, QWidget *_parent ) :
                                     AbstractController( _p_i, _parent )
{
    RTL_UNAFFECTED_WIDGET
    controlLayout = new QHBoxLayout( this );
    controlLayout->setContentsMargins( 0, 0, 0, 0 );
    controlLayout->setSpacing( 0 );
#ifdef DEBUG_LAYOUT
    setStyleSheet( "background: orange ");
#endif


    QString line = getSettings()->value( "MainWindow/AdvToolbar", ADV_TB_DEFAULT )
        .toString();
    parseAndCreate( line, controlLayout );
}

InputControlsWidget::InputControlsWidget( intf_thread_t *_p_i, QWidget *_parent ) :
                                     AbstractController( _p_i, _parent )
{
    RTL_UNAFFECTED_WIDGET
    controlLayout = new QHBoxLayout( this );
    controlLayout->setContentsMargins( 0, 0, 0, 0 );
    controlLayout->setSpacing( 0 );
#ifdef DEBUG_LAYOUT
    setStyleSheet( "background: green ");
#endif

    /* the seek row: elapsed, slider, remaining (DESIGN_SPEC 3) */
    const Theme *t = Theme::instance();
    controlLayout->setContentsMargins( t->px( Deck::PadX ), t->px( Deck::PadTop ), t->px( Deck::PadX ), 0 );
    controlLayout->setSpacing( t->px( Deck::SeekRowGap ) );

    QString line = getSettings()->value( "MainWindow/InputToolbar", INPT_TB_DEFAULT ).toString();
    parseAndCreate( line, controlLayout );
    QWidget *previous = NULL;
    tabInLayoutOrder( controlLayout, previous );
}
/**********************************************************************
 * Fullscrenn control widget
 **********************************************************************/
FullscreenControllerWidget::FullscreenControllerWidget( intf_thread_t *_p_i, QWidget *_parent )
                           : AbstractController( _p_i, _parent )
{
    RTL_UNAFFECTED_WIDGET
    i_mouse_last_x      = -1;
    i_mouse_last_y      = -1;
    b_mouse_over        = false;
    i_mouse_last_move_x = -1;
    i_mouse_last_move_y = -1;
#if HAVE_TRANSPARENCY
    b_slow_hide_begin   = false;
    i_slow_hide_timeout = 1;
#endif
    b_fullscreen        = false;
    i_hide_timeout      = 1;
    i_screennumber      = -1;
    b_keysTaken         = false;

    vout.clear();

    /* the immersive bar's glass (paintEvent): rounded, no square shadow */
    setWindowFlags( Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                    | Qt::X11BypassWindowManagerHint );
    setAttribute( Qt::WA_TranslucentBackground );
    setAttribute( Qt::WA_ShowWithoutActivating );
    setMinimumWidth( FSC_WIDTH );
    isWideFSC = false;

    setFrameShape( QFrame::NoFrame );
    setSizePolicy( QSizePolicy::Minimum, QSizePolicy::Minimum );

    /* the deck's own padding and gaps, as ControlsWidget's */
    const Theme *t = Theme::instance();
    QVBoxLayout *controlLayout2 = new QVBoxLayout( this );
    controlLayout2->setContentsMargins( 0, 0, 0, 0 );
    controlLayout2->setSpacing( 0 );

    /* First line */
    InputControlsWidget *inputC = new InputControlsWidget( p_intf, this );
    controlLayout2->addWidget( inputC );

    controlLayout = new QHBoxLayout;
    controlLayout->setContentsMargins( t->px( Deck::PadX ), t->px( Deck::RowGap ),
                                       t->px( Deck::PadX ), t->px( Deck::PadBottom ) );
    controlLayout->setSpacing( t->px( Deck::Gap ) );
    QString line = getSettings()->value( "MainWindow/FSCtoolbar", FSC_TB_DEFAULT ).toString();
    parseAndCreate( line, controlLayout );
    addMoreButton( controlLayout );
    controlLayout2->addLayout( controlLayout );
    /* Tab reaches it (takeFocus): in the order on screen, as the deck */
    QWidget *previous = NULL;
    tabInLayoutOrder( controlLayout, previous );

    /* hiding timer */
    p_hideTimer = new QTimer( this );
    p_hideTimer->setSingleShot( true );
    /* not with one of its popovers or menus open, as the immersive bar:
     * they point at its buttons; it looks again after another idle time */
    connect( p_hideTimer, &QTimer::timeout, this, [this]() {
        if( QApplication::activePopupWidget() )
            planHideFSC();
        else
            hideFSC();
    } );

    /* slow hiding timer */
#if HAVE_TRANSPARENCY
    p_slowHideTimer = new QTimer( this );
    connect( p_slowHideTimer, &QTimer::timeout, this, &FullscreenControllerWidget::slowHideFSC );
    f_opacity = var_InheritFloat( p_intf, "qt-fs-opacity" );
#endif

    i_sensitivity = var_InheritInteger( p_intf, "qt-fs-sensitivity" );

    vlc_mutex_init_recursive( &lock );

    connect( THEMIM->getIM(), &InputManager::voutListChanged,
             this, &FullscreenControllerWidget::setVoutList, Qt::DirectConnection );

    /* First Move */
    previousPosition = getSettings()->value( "FullScreen/pos" ).toPoint();
    screenRes = getSettings()->value( "FullScreen/screen" ).toRect();
    isWideFSC = getSettings()->value( "FullScreen/wide" ).toBool();

    connect( this, QOverload<bool>::of(&FullscreenControllerWidget::fullscreenChanged), THEMIM, &MainInputManager::changeFullscreen );

    Q_ASSERT( _parent );
    _parent->installEventFilter( this );
}

FullscreenControllerWidget::~FullscreenControllerWidget()
{
    QWidget *wParent = parentWidget();
    Q_ASSERT( wParent );
    wParent->removeEventFilter( this );

    getSettings()->setValue( "FullScreen/pos", previousPosition );
    getSettings()->setValue( "FullScreen/screen", screenRes );
    getSettings()->setValue( "FullScreen/wide", isWideFSC );

    setVoutList( NULL, 0 );
    vlc_mutex_destroy( &lock );
}

void FullscreenControllerWidget::restoreFSC()
{
    /* the deck within its screen (less the margins centerFSC leaves), the
     * rest in its More menu */
    if( targetScreen() >= 0 )
        fitDeck( QGuiApplication::screens()[ targetScreen() ]->geometry().width()
                 - ( isWideFSC ? 0 : 2 * Theme::instance()->px( VideoOverlay::ImmersiveMargin ) ) );

    if( !isWideFSC )
    {
        /* Restore half-bar and re-centre if needed */
        setMinimumWidth( FSC_WIDTH );
        adjustSize();

        if ( targetScreen() < 0 )
            return;

        QRect currentRes = QGuiApplication::screens()[ targetScreen() ]->geometry();
        QWindow *wh = windowHandle();
        if ( wh != Q_NULLPTR )
        {
            wh->setScreen(QGuiApplication::screens()[targetScreen()]);
        }

        /* all of it: a position saved for a shorter bar (an older deck, a
         * smaller scale) would push its bottom row off the screen */
        if( currentRes == screenRes &&
            currentRes.contains( QRect( previousPosition, size() ) ) )
        {
            /* Restore to the last known position */
            move( previousPosition );
        }
        else
        {
            /* FSC is out of screen or screen resolution changed */
            msg_Dbg( p_intf, "Recentering the Fullscreen Controller" );
            centerFSC( targetScreen() );
            screenRes = currentRes;
            previousPosition = pos();
        }
    }
    else
    {
        /* Dock at the bottom of the screen */
        updateFullwidthGeometry( targetScreen() );
    }
}

void FullscreenControllerWidget::centerFSC( int number )
{
    QRect currentRes = QGuiApplication::screens()[ number ]->geometry();

    /* screen has changed, calculate new position: off the bottom edge as
     * the immersive bar is off the video's */
    QPoint pos = QPoint( currentRes.x() + (currentRes.width() / 2) - (width() / 2),
            currentRes.y() + currentRes.height() - height()
            - Theme::instance()->px( VideoOverlay::ImmersiveMargin ) );
    move( pos );
}

/**
 * Show fullscreen controller
 */
void FullscreenControllerWidget::showFSC()
{
    restoreFSC();

#if HAVE_TRANSPARENCY
    setWindowOpacity( f_opacity );
#endif

    show();
}

/**
 * Plane to hide fullscreen controller
 */
void FullscreenControllerWidget::planHideFSC()
{
    vlc_mutex_lock( &lock );
    /* the immersive bar's idle time at least; a longer mouse-hide-timeout
     * still counts */
    int i_timeout = std::max( i_hide_timeout,
                              RedesignTokens::Motion::ImmersiveIdle );
    vlc_mutex_unlock( &lock );

    p_hideTimer->start( i_timeout );

#if HAVE_TRANSPARENCY
    /* then its fade, in the last of that time (none with reduced motion) */
    i_slow_hide_timeout = Theme::instance()->duration( Theme::ImmersiveFade );
    b_slow_hide_begin = i_slow_hide_timeout > 0;
    if( b_slow_hide_begin )
        p_slowHideTimer->start( i_timeout - i_slow_hide_timeout );
    else
        p_slowHideTimer->stop();
#endif
}

/**
 * Hidding fullscreen controller slowly
 * Linux: need composite manager
 * Windows: it is blinking, so it can be enabled by define TRASPARENCY
 */
void FullscreenControllerWidget::slowHideFSC()
{
#if HAVE_TRANSPARENCY
    if( b_slow_hide_begin && QApplication::activePopupWidget() )
        planHideFSC();   /* no fade either: see p_hideTimer */
    else if( b_slow_hide_begin )
    {
        b_slow_hide_begin = false;

        p_slowHideTimer->stop();
        /* the fade time in steps of 0.02 */
        p_slowHideTimer->start( (int)( i_slow_hide_timeout / ( windowOpacity() * 50 ) ) );

    }
    else
    {
         if ( windowOpacity() > 0.0 )
         {
             /* we should use 0.01 because of 100 pieces ^^^
                but than it cannt be done in time */
             setWindowOpacity( windowOpacity() - 0.02 );
         }

         if ( windowOpacity() <= 0.0 )
             p_slowHideTimer->stop();
    }
#endif
}

void FullscreenControllerWidget::updateFullwidthGeometry( int number )
{
    QRect screenGeometry = QGuiApplication::screens()[ number ]->geometry();
    setMinimumWidth( screenGeometry.width() );
    setGeometry( screenGeometry.x(), screenGeometry.y() + screenGeometry.height() - height(), screenGeometry.width(), height() );
    adjustSize();
}

/* docked full width at the screen's bottom, square; floating, rounded */
void FullscreenControllerWidget::paintEvent( QPaintEvent * )
{
    paintDeckGlass( this, isWideFSC ? 0 : Theme::instance()->metric( Theme::RadiusTile ) );
}

void FullscreenControllerWidget::toggleFullwidth()
{
    /* Toggle isWideFSC switch */
    isWideFSC = !isWideFSC;

    restoreFSC();
}


void FullscreenControllerWidget::setTargetScreen(int screennumber)
{
    i_screennumber = screennumber;
}


int FullscreenControllerWidget::targetScreen()
{
    if( i_screennumber < 0 || i_screennumber >= QGuiApplication::screens().length() )
    {
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
        auto *screen = QGuiApplication::screenAt( p_intf->p_sys->p_mi->pos() );
        if (screen != nullptr)
        {
            for (qsizetype i = 0; i < QGuiApplication::screens().length(); i++)
            {
                if (screen == QGuiApplication::screens()[i])
                    return i;
            }
        }
        return -1;
#else
        return QApplication::desktop()->screenNumber( p_intf->p_sys->p_mi );
#endif
    }
    return i_screennumber;
}

/**
 * event handling
 * events: show, hide, start timer for hiding
 */
void FullscreenControllerWidget::customEvent( QEvent *event )
{
    bool b_fs;

    switch( (int)event->type() )
    {
        /* This is used when the 'i' hotkey is used, to force quick toggle */
        case IMEvent::FullscreenControlToggle:
            vlc_mutex_lock( &lock );
            b_fs = b_fullscreen;
            vlc_mutex_unlock( &lock );

            if( b_fs )
            {
                if( isHidden() )
                {
                    p_hideTimer->stop();
                    showFSC();
                }
                else
                    hideFSC();
            }
            break;
        /* Event called to Show the FSC on mouseChanged() */
        case IMEvent::FullscreenControlShow:
            vlc_mutex_lock( &lock );
            b_fs = b_fullscreen;
            vlc_mutex_unlock( &lock );

            if( b_fs && ( isHidden()
#if HAVE_TRANSPARENCY
                 || p_slowHideTimer->isActive()
#endif
                    ) )
                showFSC();

            break;
        /* Start the timer to hide later, called usually with above case */
        case IMEvent::FullscreenControlPlanHide:
            if( !b_mouse_over ) // Only if the mouse is not over FSC
                planHideFSC();
            break;
        /* Hide */
        case IMEvent::FullscreenControlHide:
            hideFSC();
            break;
        default:
            break;
    }
}

bool FullscreenControllerWidget::eventFilter( QObject *watched, QEvent *event )
{
    const QWidget *wParent = parentWidget();
    Q_ASSERT( wParent );

    if ( watched == wParent && event->type() == QEvent::ActivationChange )
    {
        /* Hide if not active */
        if ( !wParent->isActiveWindow() && !isActiveWindow() )
            hideFSC();
    }
    /* Tab in full screen: the keys into the controller, as in the
     * immersive bar (Esc gives them back) */
    if ( watched == wParent && event->type() == QEvent::KeyPress )
    {
        const QKeyEvent *ke = static_cast<QKeyEvent *>( event );
        if ( ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::NoModifier && takeFocus() )
            return true;
    }

    return AbstractController::eventFilter( watched, event );
}

bool FullscreenControllerWidget::nativeEvent( const QByteArray &type, void *message, long *result )
{
#ifdef _WIN32
    /* a click is not a request for the keys: the video keeps them (Tab
     * still gives them to the controller, takeFocus) */
    MSG *msg = static_cast<MSG *>( message );
    if( msg->message == WM_MOUSEACTIVATE )
    {
        *result = MA_NOACTIVATE;
        return true;
    }
#endif
    return AbstractController::nativeEvent( type, message, result );
}

/**
 * On mouse move
 * moving with FSC
 */
void FullscreenControllerWidget::mouseMoveEvent( QMouseEvent *event )
{
    if( event->buttons() == Qt::LeftButton )
    {
        if( i_mouse_last_x == -1 || i_mouse_last_y == -1 )
            return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const auto pos = event->globalPosition();
#else
        const auto pos = event->globalPos();
#endif
        int i_moveX = pos.x() - i_mouse_last_x;
        int i_moveY = pos.y() - i_mouse_last_y;

        const QRect screenRect = QGuiApplication::screens()[ targetScreen() ]->geometry();

        const int i_x = qBound( screenRect.left(), x() + i_moveX, screenRect.right() - width() );
        const int i_y = qBound( screenRect.top(),  y() + i_moveY, screenRect.bottom() - height() );

        move( i_x, i_y );

        i_mouse_last_x = pos.x();
        i_mouse_last_y = pos.y();
    }
}

/**
 * On mouse press
 * store position of cursor
 */
void FullscreenControllerWidget::mousePressEvent( QMouseEvent *event )
{
    if( isWideFSC ) return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    auto pos = event->globalPosition();
#else
    auto pos = event->globalPos();
#endif
    i_mouse_last_x = pos.x();
    i_mouse_last_y = pos.y();
    event->accept();
}

void FullscreenControllerWidget::mouseReleaseEvent( QMouseEvent *event )
{
    if( isWideFSC ) return;
    i_mouse_last_x = -1;
    i_mouse_last_y = -1;
    event->accept();

    // Save the new FSC position
    previousPosition = pos();
}

/**
 * On mouse go above FSC
 */
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
void FullscreenControllerWidget::enterEvent( QEnterEvent *event )
#else
void FullscreenControllerWidget::enterEvent( QEvent *event )
#endif
{
    b_mouse_over = true;

    p_hideTimer->stop();
#if HAVE_TRANSPARENCY
    p_slowHideTimer->stop();
    setWindowOpacity( f_opacity );
#endif
    event->accept();
}

/**
 * On mouse go out from FSC
 */
void FullscreenControllerWidget::leaveEvent( QEvent *event )
{
    planHideFSC();

    b_mouse_over = false;
    event->accept();
}

/**
 * When you get pressed key, send it to video output
 */
void FullscreenControllerWidget::keyPressEvent( QKeyEvent *event )
{
    if ( event->key() == Qt::Key_Escape && b_keysTaken )
    {
        /* Tab gave it the keys: hand them back to the video, then Esc does
         * what it does there (leaves full screen by default), as in stock */
        hideFSC();
        parentWidget()->activateWindow();
    }
    emit keyPressed( event );
}

/* Shows it and gives the keys to its first control */
bool FullscreenControllerWidget::takeFocus()
{
    vlc_mutex_lock( &lock );
    const bool b_fs = b_fullscreen;
    vlc_mutex_unlock( &lock );
    if ( !b_fs )
        return false;
    QWidget *w = firstTabStop( this );
    if ( !w )
        return false;
    /* no hide while it has the keys: the mouse plans one again */
    p_hideTimer->stop();
#if HAVE_TRANSPARENCY
    p_slowHideTimer->stop();
#endif
    showFSC();
    w->setFocus( Qt::TabFocusReason );
    activateWindow();
    b_keysTaken = true;
    return true;
}

/* */
int FullscreenControllerWidget::FullscreenChanged( vlc_object_t *obj,
        const char *, vlc_value_t, vlc_value_t new_val, void *data )
{
    vout_thread_t *p_vout = (vout_thread_t *) obj;

    msg_Dbg( p_vout, "Qt: Fullscreen state changed" );
    FullscreenControllerWidget *p_fs = (FullscreenControllerWidget *)data;

    p_fs->fullscreenChanged( p_vout, new_val.b_bool, var_GetInteger( p_vout, "mouse-hide-timeout" ) );
    p_fs->emit fullscreenChanged( new_val.b_bool );

    return VLC_SUCCESS;
}
/* */
static int FullscreenControllerWidgetMouseMoved( vlc_object_t *obj,
        const char *, vlc_value_t, vlc_value_t new_val, void *data )
{
    vout_thread_t *p_vout = (vout_thread_t *) obj;
    FullscreenControllerWidget *p_fs = (FullscreenControllerWidget *)data;

    /* Get the value from the Vout - Trust the vout more than Qt */
    p_fs->mouseChanged( p_vout, new_val.coords.x, new_val.coords.y );

    return VLC_SUCCESS;
}

/**
 * It is call to update the list of vout handled by the fullscreen controller
 */
void FullscreenControllerWidget::setVoutList( vout_thread_t **pp_vout, int i_vout )
{
    QList<vout_thread_t*> del;
    QList<vout_thread_t*> add;

    QList<vout_thread_t*> set;

    /* */
    for( int i = 0; i < i_vout; i++ )
        set += pp_vout[i];

    /* Vout to remove */
    vlc_mutex_lock( &lock );
    foreach( vout_thread_t *p_vout, vout )
    {
        if( !set.contains( p_vout ) )
            del += p_vout;
    }
    vlc_mutex_unlock( &lock );

    foreach( vout_thread_t *p_vout, del )
    {
        var_DelCallback( p_vout, "fullscreen",
                         FullscreenControllerWidget::FullscreenChanged, this );
        vlc_mutex_lock( &lock );
        fullscreenChanged( p_vout, false, 0 );
        vout.removeAll( p_vout );
        vlc_mutex_unlock( &lock );

        vlc_object_release( VLC_OBJECT(p_vout) );
    }

    /* Vout to track */
    vlc_mutex_lock( &lock );
    foreach( vout_thread_t *p_vout, set )
    {
        if( !vout.contains( p_vout ) )
            add += p_vout;
    }
    vlc_mutex_unlock( &lock );

    foreach( vout_thread_t *p_vout, add )
    {
        vlc_object_hold( VLC_OBJECT(p_vout) );

        vlc_mutex_lock( &lock );
        vout.append( p_vout );
        var_AddCallback( p_vout, "fullscreen",
                         FullscreenControllerWidget::FullscreenChanged, this );
        /* I miss a add and fire */
        emit fullscreenChanged( p_vout, var_InheritBool( p_vout, "fullscreen" ),
                           var_GetInteger( p_vout, "mouse-hide-timeout" ) );
        vlc_mutex_unlock( &lock );
    }
}
/**
 * Register and unregister callback for mouse moving
 */
void FullscreenControllerWidget::fullscreenChanged( vout_thread_t *p_vout,
        bool b_fs, int i_timeout )
{
    /* FIXME - multiple vout (ie multiple mouse position ?) and thread safety if multiple vout ? */

    vlc_mutex_lock( &lock );
    /* Entering fullscreen, register callback */
    if( b_fs && !b_fullscreen )
    {
        msg_Dbg( p_vout, "Qt: Entering Fullscreen" );
        b_fullscreen = true;
        i_hide_timeout = i_timeout;
        var_AddCallback( p_vout, "mouse-moved",
                FullscreenControllerWidgetMouseMoved, this );
    }
    /* Quitting fullscreen, unregistering callback */
    else if( !b_fs && b_fullscreen )
    {
        msg_Dbg( p_vout, "Qt: Quitting Fullscreen" );
        b_fullscreen = false;
        i_hide_timeout = i_timeout;
        var_DelCallback( p_vout, "mouse-moved",
                FullscreenControllerWidgetMouseMoved, this );

        /* Force fs hiding */
        IMEvent *eHide = new IMEvent( IMEvent::FullscreenControlHide, 0 );
        QApplication::postEvent( this, eHide );
    }
    vlc_mutex_unlock( &lock );
}

/**
 * Mouse change callback (show/hide the controller on mouse movement)
 */
void FullscreenControllerWidget::mouseChanged( vout_thread_t *, int i_mousex, int i_mousey )
{
    const QWidget *wParent = parentWidget();
    Q_ASSERT( wParent );

    /* Ignore mouse events if not active */
    if ( !wParent->isActiveWindow() &&  !isActiveWindow() ) return;

    bool b_toShow;

    /* FIXME - multiple vout (ie multiple mouse position ?) and thread safety if multiple vout ? */

    b_toShow = false;
    if( ( i_mouse_last_move_x == -1 || i_mouse_last_move_y == -1 ) ||
        ( abs( i_mouse_last_move_x - i_mousex ) > i_sensitivity ||
          abs( i_mouse_last_move_y - i_mousey ) > i_sensitivity ) )
    {
        i_mouse_last_move_x = i_mousex;
        i_mouse_last_move_y = i_mousey;
        b_toShow = true;
    }

    if( b_toShow )
    {
        /* Show event */
        IMEvent *eShow = new IMEvent( IMEvent::FullscreenControlShow, 0 );
        QApplication::postEvent( this, eShow );

        /* Plan hide event */
        IMEvent *eHide = new IMEvent( IMEvent::FullscreenControlPlanHide, 0 );
        QApplication::postEvent( this, eHide );
    }
}

