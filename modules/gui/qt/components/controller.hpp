/*****************************************************************************
 * controller.hpp : Controller for the main interface
 ****************************************************************************
 * Copyright (C) 2006-2008 the VideoLAN team
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb@videolan.org>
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

#ifndef QVLC_CONTROLLER_H_
#define QVLC_CONTROLLER_H_

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "qt.hpp"

#include "util/redesign_icons.hpp"
#include "menus.hpp"                                    /* MENU_KEY_* */

#include <QFrame>
#include <QIcon>
#include <QString>

/* The redesign's deck (DESIGN_SPEC 3); read only when the key is unset, so
 * saved layouts stay as they are. The DVD menu buttons (37) left the deck:
 * they are in the Playback menu and the toolbar editor. The expert controls
 * (A-B, frame, snapshot, record, aspect ratio) are the Advanced Controls row
 * (39), shown by View > Advanced Controls (DESIGN_SPEC principle 2); every
 * item shows while it fits, the rest go to the deck's More menu
 * (AbstractController::fitDeck). */
#define MAIN_TB1_DEFAULT "38;65"
#define MAIN_TB2_DEFAULT "0-2;3;1;4;32;20;19;39;65;26;42;9;10;27;7;32;35-4"
#define ADV_TB_DEFAULT "13;14;11;12;41"
#define INPT_TB_DEFAULT "43;33-4;44"
#define FSC_TB_DEFAULT "0-2;3;1;4;32;20;19;13;14;11;12;41;65;26;42;9;10;8;25;32;35-4"

#define I_PLAY_TOOLTIP N_("Play\nIf the playlist is empty, open a medium")

class QBoxLayout;
class QHBoxLayout;

class QAbstractButton;
class QToolButton;
class QMenu;

class WidgetListing;

class QSignalMapper;
class QTimer;

typedef enum buttonType_e
{
    PLAY_BUTTON,
    STOP_BUTTON,
    OPEN_BUTTON,
    PREV_SLOW_BUTTON,
    NEXT_FAST_BUTTON,
    SLOWER_BUTTON,
    FASTER_BUTTON,
    FULLSCREEN_BUTTON,
    DEFULLSCREEN_BUTTON,
    EXTENDED_BUTTON,
    PLAYLIST_BUTTON,
    SNAPSHOT_BUTTON,
    RECORD_BUTTON,
    ATOB_BUTTON,
    FRAME_BUTTON,
    REVERSE_BUTTON,
    SKIP_BACK_BUTTON,
    SKIP_FW_BUTTON,
    QUIT_BUTTON,
    RANDOM_BUTTON,
    LOOP_BUTTON,
    INFO_BUTTON,
    PREVIOUS_BUTTON,
    NEXT_BUTTON,
    OPEN_SUB_BUTTON,
    FULLWIDTH_BUTTON,
    TRACKS_BUTTON,
    MINIPLAYER_BUTTON,
    BUTTON_MAX,

    SPLITTER = 0x20,
    INPUT_SLIDER,
    TIME_LABEL,
    VOLUME,
    VOLUME_SPECIAL,
    MENU_BUTTONS,
    TELETEXT_BUTTONS,
    ADVANCED_CONTROLLER,
    PLAYBACK_BUTTONS,
    ASPECT_RATIO_COMBOBOX,
    SPEED_LABEL,
    TIME_LABEL_ELAPSED,
    TIME_LABEL_REMAINING,
    SPECIAL_MAX,

    WIDGET_SPACER = 0x40,
    WIDGET_SPACER_EXTEND,
    WIDGET_MAX,
} buttonType_e;


static const char* const nameL[BUTTON_MAX] = { N_("Play"), N_("Stop"), N_("Open"),
    N_("Previous / Backward"), N_("Next / Forward"), N_("Slower"), N_("Faster"), N_("Fullscreen"),
    N_("De-Fullscreen"), N_("Extended panel"), N_("Playlist"), N_("Snapshot"),
    N_("Record"), N_("A→B Loop"), N_("Frame By Frame"), N_("Trickplay Reverse"),
    N_("Step backward" ), N_("Step forward"), N_("Quit"), N_("Random"),
    N_("Loop / Repeat"), N_("Information"), N_("Previous"), N_("Next"),
    N_("Open subtitles"), N_("Dock fullscreen controller"),
    N_("Audio and subtitle tracks"), N_("Mini player")
};
static const char* const tooltipL[BUTTON_MAX] = { I_PLAY_TOOLTIP,
    N_("Stop playback"), N_("Open a medium"),
    N_("Previous media in the playlist, skip backward when held"),
    N_("Next media in the playlist, skip forward when held"), N_("Slower"), N_("Faster"),
    N_("Toggle the video in fullscreen"), N_("Toggle the video out fullscreen"),
    N_("Show extended settings" ), N_( "Toggle playlist" ),
    N_( "Take a snapshot" ), N_( "Record" ),
    N_( "Loop from point A to point B continuously." ), N_("Frame by frame"),
    N_("Reverse"), N_("Step backward"), N_("Step forward"), N_("Quit"),
    N_("Random"), N_("Change the loop and repeat modes"), N_("Information"),
    N_("Previous media in the playlist"), N_("Next media in the playlist"),
    N_("Open subtitle file"),
    N_("Dock/undock fullscreen controller to/from bottom of screen"),
    N_("Audio and subtitle tracks"), N_("Mini player"),
};
/* The icons (RedesignIcons names), same order: the deck and the toolbar editor */
static const char* const deckIconL[BUTTON_MAX] = {
    RedesignIcons::IconPlay, RedesignIcons::IconStop, RedesignIcons::IconOpen,
    RedesignIcons::IconPrevious, RedesignIcons::IconNext, RedesignIcons::IconSlower,
    RedesignIcons::IconFaster, RedesignIcons::IconFullscreen, RedesignIcons::IconDefullscreen,
    RedesignIcons::IconEffects, RedesignIcons::IconPlaylist, RedesignIcons::IconSnapshot,
    RedesignIcons::IconRecord, RedesignIcons::IconAtoB, RedesignIcons::IconFrame,
    RedesignIcons::IconReverse, RedesignIcons::IconJumpBackward, RedesignIcons::IconJumpForward,
    RedesignIcons::IconQuit, RedesignIcons::IconShuffle, RedesignIcons::IconRepeat,
    RedesignIcons::IconInfo, RedesignIcons::IconPrevious, RedesignIcons::IconNext,
    RedesignIcons::IconAddSubtitle, RedesignIcons::IconDockController,
    RedesignIcons::IconTracks, RedesignIcons::IconMiniPlayer
};
/* The shortcut a button's tooltip shows: a key-* hotkey variable, or the
 * Qt sequence of the menu entry it mirrors (menus.cpp); NULL for none */
static const char* const hotkeyL[BUTTON_MAX] = {
    "key-play-pause", "key-stop", MENU_KEY_OPEN_FILE, "key-prev", "key-next", "key-slower",
    "key-faster", "key-toggle-fullscreen", "key-leave-fullscreen", MENU_KEY_EFFECTS,
    MENU_KEY_PLAYLIST, "key-snapshot", "key-record", MENU_KEY_ATOB, "key-frame-next", NULL,
    "key-jump-short", "key-jump+short", "key-quit", "key-random", "key-loop",
    MENU_KEY_MEDIA_INFO, "key-prev", "key-next",
    NULL, NULL, NULL, NULL
};

/* A deck icon: tx2 at rest, accent when checked (on), 35 % when disabled;
 * the on-accent glyph of the play circle with onAccent. Follows the theme. */
QIcon deckIcon( const char *name, bool onAccent = false );

/* A deck icon button (DESIGN_SPEC 3): the token sizes, the deck role, Tab
 * focus and the hotkey property's shortcut in its tooltip */
void setupDeckButton( intf_thread_t *, QAbstractButton * );

enum
{
   WIDGET_NORMAL = 0x0,
   WIDGET_FLAT   = 0x1,
   WIDGET_BIG    = 0x2,
   WIDGET_SHINY  = 0x4,
};

class AdvControlsWidget;
class AbstractController : public QFrame
{
    friend class WidgetListing; /* For ToolBar Edition HACKS */

    Q_OBJECT
public:
    AbstractController( intf_thread_t  *_p_i, QWidget *_parent = 0 );

protected:
    intf_thread_t       *p_intf;

    QSignalMapper       *toolbarActionsMapper;
    QBoxLayout          *controlLayout;
    /* Change to BoxLayout if both dir are needed */

    AdvControlsWidget   *advControls;

    void parseAndCreate( const QString& config, QBoxLayout *controlLayout );

    virtual void createAndAddWidget( QBoxLayout *controlLayout, int i_index,
                                     buttonType_e i_type, int i_option );

    QWidget *createWidget( buttonType_e, int options = WIDGET_NORMAL );

    /* The owner's I2 rule: every item shows while the deck fits in room;
     * the optional ones that do not go, lowest rank first, into the More
     * (⋯) menu at the end of the deck, which shows only then */
    void addMoreButton( QBoxLayout * );
    void fitDeck( int room );
    QList<QWidget *> rankedItems() const;   /* lowest rank first */
    QToolButton *moreButton;                /* NULL without addMoreButton */
private:
    void setupButton( QAbstractButton *b ) { setupDeckButton( p_intf, b ); }
    QFrame *discFrame();
    QFrame *telexFrame();
    void applyAttributes( QToolButton *, bool b_flat, bool b_big );

    QHBoxLayout         *buttonGroupLayout;
    void buildMoreMenu( QMenu * );
protected slots:
    virtual void setStatus( int );

signals:
    void inputExists( bool ); /// This might be useful in the IM ?
    void inputPlaying( bool ); /// This might be useful in the IM ?
    void inputIsRecordable( bool ); /// same ?
    void inputIsTrickPlayable( bool ); /// same ?
};

/* Advanced Button Bar */
class AdvControlsWidget : public AbstractController
{
    Q_OBJECT
public:
    AdvControlsWidget( intf_thread_t *, QWidget *_parent = 0 );
};

/* Slider Bar */
class InputControlsWidget : public AbstractController
{
    Q_OBJECT
public:
    InputControlsWidget( intf_thread_t * , QWidget *_parent = 0 );
};

/* Button Bar */
class ControlsWidget : public AbstractController
{
    Q_OBJECT
public:
    /* p_intf, advanced control visible or not, blingbling or not */
    ControlsWidget( intf_thread_t *_p_i, bool b_advControls,
                    QWidget *_parent = 0 );
    /* the width with the optional items in the More menu: the window's minimum */
    int compactWidth() const;
    /* as narrow as compactWidth: fitDeck moves the rest to More */
    QSize minimumSizeHint() const Q_DECL_OVERRIDE;

protected:
    friend class MainInterface;
    void resizeEvent( QResizeEvent * ) Q_DECL_OVERRIDE;
    bool event( QEvent * ) Q_DECL_OVERRIDE;

    bool advancedAvailable();
    bool b_advancedVisible;

protected slots:
    void toggleAdvanced();

signals:
    void advancedControlsToggled( bool );
};


/* to trying transparency with fullscreen controller on windows enable that */
/* it can be enabled on-non windows systems,
   but it will be transparent only with composite manager */
#define HAVE_TRANSPARENCY 1

/* Default value of opacity for FS controller */
#define DEFAULT_OPACITY 0.70

/* Used to restore the minimum width after a full-width switch */
#define FSC_WIDTH 800

/***********************************
 * Fullscreen controller
 ***********************************/
class FullscreenControllerWidget : public AbstractController
{
    Q_OBJECT
public:
    FullscreenControllerWidget( intf_thread_t *, QWidget *_parent = 0  );
    virtual ~FullscreenControllerWidget();

    /* Vout */
    void fullscreenChanged( vout_thread_t *, bool b_fs, int i_timeout );
    void mouseChanged( vout_thread_t *, int i_mousex, int i_mousey );
    void toggleFullwidth();
    void updateFullwidthGeometry( int number );
    int targetScreen();
    void setTargetScreen( int );

private:
    static int FullscreenChanged( vlc_object_t *obj,
                    const char *, vlc_value_t, vlc_value_t new_val, void *data );

signals:
    void keyPressed( QKeyEvent * );
    void fullscreenChanged( bool );

public slots:
    void setVoutList( vout_thread_t **, int );

protected:
    friend class MainInterface;

    void mouseMoveEvent( QMouseEvent *event ) Q_DECL_OVERRIDE;
    void mousePressEvent( QMouseEvent *event ) Q_DECL_OVERRIDE;
    void mouseReleaseEvent( QMouseEvent *event ) Q_DECL_OVERRIDE;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    void enterEvent( QEnterEvent *event ) Q_DECL_OVERRIDE;
#else
    void enterEvent( QEvent *event ) Q_DECL_OVERRIDE;
#endif
    void leaveEvent( QEvent *event ) Q_DECL_OVERRIDE;
    void keyPressEvent( QKeyEvent *event ) Q_DECL_OVERRIDE;
    void paintEvent( QPaintEvent * ) Q_DECL_OVERRIDE;

    void customEvent( QEvent *event ) Q_DECL_OVERRIDE;

    bool eventFilter( QObject *watched, QEvent *event ) Q_DECL_OVERRIDE;
    bool nativeEvent( const QByteArray &, void *, long * ) Q_DECL_OVERRIDE;

    bool takeFocus();

private slots:
    void showFSC();
    void planHideFSC();
    void hideFSC() { b_keysTaken = false; hide(); }
    void slowHideFSC();
    void restoreFSC();
    void centerFSC( int );

private:
    QTimer *p_hideTimer;
#if HAVE_TRANSPARENCY
    QTimer *p_slowHideTimer;
    bool b_slow_hide_begin;
    int  i_slow_hide_timeout;
    float f_opacity;
#endif

    int i_mouse_last_x, i_mouse_last_y;
    bool b_mouse_over;
    int i_screennumber;
    QRect screenRes;
    QRect previousScreenRes;
    QPoint previousPosition;

    /* List of vouts currently tracked */
    QList<vout_thread_t *> vout;

    /* Shared variable between FSC and VLC (protected by a lock) */
    vlc_mutex_t lock;
    bool        b_fullscreen;
    int         i_hide_timeout;  /* FSC hiding timeout, same as mouse hiding timeout */
    int i_mouse_last_move_x;
    int i_mouse_last_move_y;

    bool isWideFSC;
    int i_sensitivity;
    bool b_keysTaken;   /* takeFocus() gave it the keys, until it hides */
};

#endif
