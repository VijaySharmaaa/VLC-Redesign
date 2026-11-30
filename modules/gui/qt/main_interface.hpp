/*****************************************************************************
 * main_interface.hpp : Main Interface
 ****************************************************************************
 * Copyright (C) 2006-2010 VideoLAN and AUTHORS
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

#ifndef QVLC_MAIN_INTERFACE_H_
#define QVLC_MAIN_INTERFACE_H_

#include "qt.hpp"

#include "util/qvlcframe.hpp"

#include <QSystemTrayIcon>
#include <QStackedWidget>
#include <QPointer>

#ifdef _WIN32
# include <shobjidl.h>
#endif

class QSettings;
class QCloseEvent;
class QMenuBar;
class QKeyEvent;
class QLabel;
class QEvent;
class VideoWidget;
class BackgroundWidget;
class PlaylistWidget;
class PlaylistPanel;
class VisualSelector;
class ControlsWidget;
class InputControlsWidget;
class FullscreenControllerWidget;
class QVBoxLayout;
class QMenu;
class QSize;
class QScreen;
class QTimer;
class StandardPLPanel;
class Toast;
class DropOverlay;
class PausedBadge;
class PlayerHeader;
class BufferingOverlay;
class ImmersiveBar;
class Sidebar;
class BreakpointWatcher;
class TitleBar;
class NowPlayingInfo;
class NowPlayingBar;
class AudioModePage;
class MiniPlayer;
struct vout_window_t;

class MainInterface : public QVLCMW
{
    Q_OBJECT

    friend class PlaylistWidget;
    friend class MiniPlayer;   /* its drops (dropEventPlay) */

public:
    /* tors */
    /* customFrame: the window has no native caption, the title bar draws
     * the window buttons (MainInterfaceWin32) */
    MainInterface( intf_thread_t *, bool customFrame = false );
    virtual ~MainInterface();

    static const QEvent::Type ToolbarsNeedRebuild;

    /* Video requests from core */
    bool getVideo( struct vout_window_t *,
                   unsigned int i_width, unsigned int i_height, bool );
    void releaseVideo( void );
    int  controlVideo( int i_query, va_list args );

    /* Getters */
    QSystemTrayIcon *getSysTray() { return sysTray; }
    QMenu *getSysTrayMenu() { return systrayMenu; }
    FullscreenControllerWidget* getFullscreenControllerWidget() { return fullscreenControls; }
    enum
    {
        CONTROLS_VISIBLE  = 0x1,
        CONTROLS_HIDDEN   = 0x2,
        CONTROLS_ADVANCED = 0x4,
    };
    enum
    {
        RAISE_NEVER,
        RAISE_VIDEO,
        RAISE_AUDIO,
        RAISE_AUDIOVIDEO,
    };
    int getControlsVisibilityStatus();
    bool isAdvancedWidgetAvailable();
    bool isPlDocked() { return ( b_plDocked != false ); }
    bool isInterfaceFullScreen() { return b_interfaceFullScreen; }
    bool isInterfaceAlwaysOnTop() { return b_interfaceOnTop; }
    bool isMiniPlayerVisible() const;
    /* Triggers the menu action whose shortcut is this key, for a window
     * whose keys its own shortcuts don't see; false when none has it */
    bool triggerShortcut( QKeyEvent * );
    /* Shows the Preferences page; false when the window can't show it now */
    bool showPreferences();
    /* the Preferences page is what the window shows */
    bool preferencesShown() const;
    StandardPLPanel* getPlaylistView();
    void showToast( const QString & );
    BreakpointWatcher *getBreakpoints() { return breakpoints; }
    /* where side sheets dock: the stack, in the content row (ExtendedDialog) */
    QWidget *getCentralStack() { return stackCentralW; }
    /* Hides QMainWindow::menuBar(), which would replace the title bar */
    QMenuBar *menuBar() const;

protected:
    void dropEventPlay( QDropEvent* event, bool b_play ) { dropEventPlay(event, b_play, true); }
    void dropEventPlay( QDropEvent *, bool, bool );
    void changeEvent( QEvent * ) Q_DECL_OVERRIDE;
    void dropEvent( QDropEvent *) Q_DECL_OVERRIDE;
    void dragEnterEvent( QDragEnterEvent * ) Q_DECL_OVERRIDE;
    void dragMoveEvent( QDragMoveEvent * ) Q_DECL_OVERRIDE;
    void dragLeaveEvent( QDragLeaveEvent * ) Q_DECL_OVERRIDE;
    void closeEvent( QCloseEvent *) Q_DECL_OVERRIDE;
    void keyPressEvent( QKeyEvent *) Q_DECL_OVERRIDE;
    void keyReleaseEvent( QKeyEvent *) Q_DECL_OVERRIDE;
    void wheelEvent( QWheelEvent * ) Q_DECL_OVERRIDE;
    bool eventFilter(QObject *, QEvent *) Q_DECL_OVERRIDE;
    virtual void toggleUpdateSystrayMenuWhenVisible(bool requestActivate = false);
    void resizeWindow(int width, int height);
    /* Called before entering and after leaving full screen */
    virtual void updateCustomFrame( bool /* fullscreen */ ) {}

protected:
    /* Main Widgets Creation */
    void createMainWidget( QSettings* );
    void createDecks( bool adv );
    void createFSC();
    void createImmersiveBar();
    void createStatusBar();
    void createPlaylist();
    void showPlaylistPanel( bool );
    void createResumePanel( QWidget *w );

    /* Systray */
    void createSystray();
    void initSystray();
    void handleSystray();

    /* Central StackWidget Management */
    void showTab( QWidget *, bool video_closing = false );
    void showVideo();
    void restoreStackOldWidget( bool video_closing = false );

    /* */
    void displayNormalView();
    void setMinimalView( bool );
    void setInterfaceFullScreen( bool );
    void computeMinimumSize( bool b_minimal );
    void followScreen();
    bool onPlayerPage() const;
    bool deckFloats() const;
    void updateDeckPlacement();
    void createVideoOverlays();
    /* The deck, or under the library once something played, the
     * now-playing bar */
    void setDeckVisible( bool );
    void setPartVisible( QWidget *, bool );
    void placeVideo();
    bool isLibraryPage( QWidget * ) const;
    /* Where Back from Preferences goes: the view it was opened from, or
     * Home for a player view with nothing left to show (or none) */
    QWidget *backTarget( QWidget * ) const;
    void updateBackLabel();

    /* */
    QSettings           *settings;
    QSystemTrayIcon     *sysTray;
    QMenu               *systrayMenu;

    QString              input_name;
    TitleBar            *titleBar;
    QVBoxLayout         *mainLayout;
    ControlsWidget      *controls;
    InputControlsWidget *inputC;
    FullscreenControllerWidget *fullscreenControls;

    /* Widgets */
    QStackedWidget      *stackCentralW;
    Toast               *toast;
    DropOverlay         *dropOverlay;
    PausedBadge         *pausedBadge;
    PlayerHeader        *playerHeader;
    BufferingOverlay    *buffering;
    ImmersiveBar        *immersiveBar;  ///< only in the immersive layout

    VideoWidget         *videoWidget;
    BackgroundWidget    *bgWidget;
    PlaylistWidget      *playlistWidget;
    PlaylistPanel       *playlistPanel;         ///< docked playlist, created on first show
    Sidebar             *sidebar;
    BreakpointWatcher   *breakpoints;
    NowPlayingInfo      *nowPlayingInfo;
    NowPlayingBar       *nowPlayingBar;
    AudioModePage       *audioPage;
    MiniPlayer          *miniPlayer;
    //VisualSelector      *visualSelector;

    /* resume panel */
    QWidget             *resumePanel;
    QTimer              *resumeTimer;
    int64_t             i_resumeTime;
    int                 i_resumePanelGrowth; /* what showing it added to the height */
    QPointer<QWidget>   focusBeforeFullScreen;

    /* Status Bar */
    QLabel              *nameLabel;
    QLabel              *cryptedLabel;

    /* Status and flags */
    QWidget             *stackCentralOldWidget;
    QPoint              lastWinPosition;
    QSize               lastWinSize;  /// To restore the same window size when leaving fullscreen
    QScreen             *lastWinScreen;

    QMap<QWidget *, QSize> stackWidgetsSizes;

    /* Flags */
    unsigned             i_notificationSetting; /// Systray Notifications
    bool                 b_autoresize;          ///< persistent resizable window
    bool                 b_videoFullScreen;     ///< --fullscreen
    bool                 b_miniAfterFullScreen; ///< the mini player, once full screen is left
    QSize                pendingVideoSize; ///< asked for behind the mini player
    bool                 b_hideAfterCreation;
    bool                 b_minimalView;         ///< Minimal video
    int                  i_minimalSidebarW;     ///< the sidebar width minimal view took
    bool                 b_interfaceFullScreen;
    bool                 b_interfaceOnTop;      ///keep UI on top
    bool                 b_pauseOnMinimize;
    bool                 b_maximizedView;
    bool                 b_isWindowTiled;
    bool                 b_altAlone;            ///< Alt pressed without another key
    /* States */
    bool                 playlistVisible;       ///< Is the playlist visible ?
    bool                 b_effectsAside;        ///< Effects sheet hidden for Preferences
//    bool                 videoIsActive;       ///< Having a video now / THEMIM->hasV
//    bool                 b_visualSelectorEnabled;
    bool                 b_plDocked;            ///< Is the playlist docked ?

    bool                 b_hasPausedWhenMinimized;
    bool                 b_statusbarVisible;
    bool                 b_nowPlayingSeen;      ///< something played: the bar can show
    bool                 b_browsing;            ///< library picked during playback
    bool                 b_audioModeCheck;      ///< new input: audio mode when audio-only

    static const Qt::Key kc[10]; /* easter eggs */
    int i_kc_offset;

public slots:
    void dockPlaylist( bool b_docked = true );
    void toggleMinimalView( bool );
    void togglePlaylist();
    void toggleUpdateSystrayMenu(bool requestActivate = false);
    void showUpdateSystrayMenu();
    void hideUpdateSystrayMenu();
    void toggleAdvancedButtons();
    void toggleInterfaceFullScreen();
    void toggleFSC();
    void setInterfaceAlwaysOnTop( bool );
    void setImmersive( bool );
    void toggleMiniPlayer();

    void setStatusBarVisibility(bool b_visible);
    void setPlaylistVisibility(bool b_visible);

    /* Manage the Video Functions from the vout threads */
    void getVideoSlot( struct vout_window_t *,
                       unsigned i_width, unsigned i_height, bool, bool * );
    void releaseVideoSlot( bool forced );

    void emitBoss();
    void emitRaise();

    virtual void reloadPrefs();
    void toolBarConfUpdated();

protected slots:
    void debug();
    void recreateToolbars();
    void setName( const QString& );
    void setVLCWindowsTitle( const QString& title = "" );
    void handleSystrayClick( QSystemTrayIcon::ActivationReason );
    void updateSystrayTooltipName( const QString& );
    void updateSystrayTooltipStatus( int );
    void showCryptedLabel( bool );

    void handleKeyPress( QKeyEvent * );

    void resizeStack( int w, int h );
    int windowWidthFor( int stackWidth, int otherWidth, bool withSidebar ) const;
    QSize stackAreaSize() const;

    void setVideoSize( unsigned int, unsigned int );
    void videoSizeChanged( int, int );
    virtual void setVideoFullScreen( bool );
    void setHideMouse( bool );
    void setVideoOnTop( bool );
    void setBoss();
    void setRaise();
    void voutReleaseMouseEvents();

    void showResumePanel( int64_t);
    void hideResumePanel();
    void resumePlayback();
    void onInputChanged( bool );
    void onVOutChanged( bool );
    void updateNowPlayingBar();
    void showNowPlaying();

signals:
    void askGetVideo( struct vout_window_t *, unsigned, unsigned, bool,
                      bool * );
    void askReleaseVideo( bool );
    void askVideoToResize( unsigned int, unsigned int );
    void askVideoSetFullScreen( bool );
    void askHideMouse( bool );
    void askVideoOnTop( bool );
    void minimalViewToggled( bool );
    void fullscreenInterfaceToggled( bool );
    void miniPlayerToggled( bool );
    void askToQuit();
    void askBoss();
    void askRaise();
    void kc_pressed(); /* easter eggs */
};

#endif
