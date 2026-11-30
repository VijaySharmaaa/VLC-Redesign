/*****************************************************************************
 * main_interface_win32.cpp : Main interface
 ****************************************************************************
 * Copyright (C) 2006-2010 VideoLAN and AUTHORS
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb@videolan.org>
 *          Hugo Beauzée-Luyssen <hugo@beauzee.fr>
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
 * along with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#if HAVE_CONFIG_H
# include "config.h"
#endif

#include "main_interface_win32.hpp"

#include "input_manager.hpp"
#include "actions_manager.hpp"
#include "dialogs_provider.hpp"
#include "components/interface_widgets.hpp"
#include "components/title_bar.hpp"
#include "util/theme.hpp"
#include "util/win_theme.hpp"

#include <QBitmap>

#include <cassert>

#include <QTimer>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>
/* the contribs only expose qplatformnativeinterface.h among the QPA
 * headers; this one is in the private include tree of the Qt version
 * (Makefile.am) */
#include VLC_QT_WSI_H

#include <windowsx.h>   /* GET_X_LPARAM */
#include <shellapi.h>   /* APPBARDATA */
#ifndef ABM_GETAUTOHIDEBAREX
# define ABM_GETAUTOHIDEBAREX 0x0000000b   /* Windows 8, missing from XP headers */
#endif
#ifndef WM_DPICHANGED
# define WM_DPICHANGED 0x02E0   /* Windows 8.1, missing from XP headers */
#endif

/* Same declaration as the Windows platform plugin, which reads "WindowsCustomMargins" */
Q_DECLARE_METATYPE(QMargins)

#define WM_APPCOMMAND 0x0319

#define APPCOMMAND_VOLUME_MUTE            8
#define APPCOMMAND_VOLUME_DOWN            9
#define APPCOMMAND_VOLUME_UP              10
#define APPCOMMAND_MEDIA_NEXTTRACK        11
#define APPCOMMAND_MEDIA_PREVIOUSTRACK    12
#define APPCOMMAND_MEDIA_STOP             13
#define APPCOMMAND_MEDIA_PLAY_PAUSE       14
#define APPCOMMAND_LAUNCH_MEDIA_SELECT    16
#define APPCOMMAND_BASS_DOWN              19
#define APPCOMMAND_BASS_BOOST             20
#define APPCOMMAND_BASS_UP                21
#define APPCOMMAND_TREBLE_DOWN            22
#define APPCOMMAND_TREBLE_UP              23
#define APPCOMMAND_MICROPHONE_VOLUME_MUTE 24
#define APPCOMMAND_MICROPHONE_VOLUME_DOWN 25
#define APPCOMMAND_MICROPHONE_VOLUME_UP   26
#define APPCOMMAND_HELP                   27
#define APPCOMMAND_OPEN                   30
#define APPCOMMAND_DICTATE_OR_COMMAND_CONTROL_TOGGLE    43
#define APPCOMMAND_MIC_ON_OFF_TOGGLE      44
#define APPCOMMAND_MEDIA_PLAY             46
#define APPCOMMAND_MEDIA_PAUSE            47
#define APPCOMMAND_MEDIA_RECORD           48
#define APPCOMMAND_MEDIA_FAST_FORWARD     49
#define APPCOMMAND_MEDIA_REWIND           50
#define APPCOMMAND_MEDIA_CHANNEL_UP       51
#define APPCOMMAND_MEDIA_CHANNEL_DOWN     52

#define FAPPCOMMAND_MOUSE 0x8000
#define FAPPCOMMAND_KEY   0
#define FAPPCOMMAND_OEM   0x1000
#define FAPPCOMMAND_MASK  0xF000

#define GET_APPCOMMAND_LPARAM(lParam) ((short)(HIWORD(lParam) & ~FAPPCOMMAND_MASK))
#define GET_DEVICE_LPARAM(lParam)     ((WORD)(HIWORD(lParam) & FAPPCOMMAND_MASK))
#define GET_MOUSEORKEY_LPARAM         GET_DEVICE_LPARAM
#define GET_FLAGS_LPARAM(lParam)      (LOWORD(lParam))
#define GET_KEYSTATE_LPARAM(lParam)   GET_FLAGS_LPARAM(lParam)

/* The title bar draws the caption from Windows 11, for its snap layouts.
 * Windows 10 (untested with a custom caption) keeps the native caption and
 * gets the menu row under it. */
MainInterfaceWin32::MainInterfaceWin32( intf_thread_t *_p_intf )
    : MainInterface( _p_intf, WinTheme::isWin11() )
    , himl( NULL )
    , p_taskbl( NULL )
    , b_frameFullScreen( false )
{
    /* Volume keys */
    _p_intf->p_sys->disable_volume_keys = var_InheritBool( _p_intf, "qt-disable-volume-keys" );
    taskbar_wmsg = RegisterWindowMessage(TEXT("TaskbarButtonCreated"));
    if (taskbar_wmsg == 0)
        msg_Warn( p_intf, "Failed to register TaskbarButtonCreated message" );
    qApp->installNativeEventFilter(this);
    /* the base constructor showed the window: later native windows get it
     * from event() */
    updateCustomFrame( isFullScreen() );
}

/* Remove only the native caption and top frame, as Windows Terminal does:
 * the side and bottom frames stay, so DWM keeps the shadow, the rounded
 * corners and the resize borders. Extending the DWM frame into the client
 * area instead would keep the shadow too but kills the Windows 11 snap
 * layouts flyout. Qt's own WM_NCCALCSIZE handler applies these "custom
 * margins", so Qt's geometry stays right. Full screen needs none. */
void MainInterfaceWin32::updateCustomFrame( bool fullscreen )
{
    if( !titleBar->hasCaptionButtons() || !windowHandle() || !windowHandle()->handle() )
        return;
    HWND hwnd = WinId( this );
    QMargins margins;
    if( !fullscreen )
    {
        /* the frames at the dpi of the window's screen: Windows 10 scales
         * the non-client area per monitor (Qt 5.6 does not know) */
        typedef UINT (WINAPI *GetDpiForWindowFn)( HWND );
        typedef BOOL (WINAPI *AdjustForDpiFn)( LPRECT, DWORD, BOOL, DWORD, UINT );
        const HMODULE user32 = GetModuleHandleW( L"user32.dll" );
        const GetDpiForWindowFn dpiFor = reinterpret_cast<GetDpiForWindowFn>(
                GetProcAddress( user32, "GetDpiForWindow" ) );
        const AdjustForDpiFn adjustForDpi = reinterpret_cast<AdjustForDpiFn>(
                GetProcAddress( user32, "AdjustWindowRectExForDpi" ) );
        RECT r = { 0, 0, 0, 0 };
        const DWORD style = GetWindowLong( hwnd, GWL_STYLE );
        const DWORD exStyle = GetWindowLong( hwnd, GWL_EXSTYLE );
        if( !dpiFor || !adjustForDpi || !adjustForDpi( &r, style, FALSE, exStyle, dpiFor( hwnd ) ) )
            AdjustWindowRectEx( &r, style, FALSE, exStyle );
        margins.setTop( r.top );
    }
    /* Qt keeps the client size when the margins change: a maximised window
     * must keep its rectangle */
    RECT before;
    const bool zoomed = IsZoomed( hwnd ) && GetWindowRect( hwnd, &before );
    /* ... and its restore rectangle must follow the margins as a normal
     * window does: Windows framed it with the old ones (the caption, at
     * the start of a maximised window), so each restart grew it by the
     * caption height. Not for a hidden window: SetWindowPlacement shows it.
     * Not to or from full screen: Qt keeps the normal rect it had, and the
     * restore rect never had the full-screen frame */
    QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
    const QMargins oldMargins = qvariant_cast<QMargins>(
            native->windowProperty( windowHandle()->handle(), "WindowsCustomMargins" ) );
    WINDOWPLACEMENT placement;
    placement.length = sizeof( placement );
    const bool placed = zoomed && oldMargins != margins && !fullscreen && !b_frameFullScreen
                     && IsWindowVisible( hwnd ) && GetWindowPlacement( hwnd, &placement );
    b_frameFullScreen = fullscreen;
    native->setWindowProperty( windowHandle()->handle(), "WindowsCustomMargins",
                               QVariant::fromValue( margins ) );
    /* Windows moved the client by the caption height; Qt learns it from a
     * queued event: take it now, or a resize() right after (the video
     * closing at the end of full screen) moves the window by that height */
    QWindowSystemInterface::flushWindowSystemEvents( QEventLoop::ExcludeUserInputEvents );
    if( zoomed )
    {
        SetWindowPos( hwnd, NULL, before.left, before.top, before.right - before.left,
                      before.bottom - before.top,
                      SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
        if( placed )
        {
            placement.rcNormalPosition.top += oldMargins.top() - margins.top();
            SetWindowPlacement( hwnd, &placement );
        }
    }
}

/* A maximised client rect covering the whole monitor reads as full screen
 * to the shell, which then keeps an auto-hide taskbar down: leave the
 * edges such a bar slides in from free, as other drawn-caption apps do.
 * window is the proposed rect: the window still has its old one, maybe on
 * another monitor. Returns whether one was found. */
static bool leaveAutoHideEdges( const RECT &window, RECT &client )
{
    typedef UINT_PTR (WINAPI *AppBarFn)( DWORD, APPBARDATA * );
    /* shell32 is not linked by the module: looked up once */
    static const AppBarFn appBar = reinterpret_cast<AppBarFn>(
            GetProcAddress( LoadLibraryW( L"shell32.dll" ), "SHAppBarMessage" ) );
    MONITORINFO mi;
    mi.cbSize = sizeof( mi );
    if( !appBar || !GetMonitorInfo( MonitorFromRect( &window, MONITOR_DEFAULTTONEAREST ), &mi ) )
        return false;
    /* the shell's own threshold: a 2 px strip lets the bar see the mouse */
    const LONG strip = 2;
    const UINT edges[] = { ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM };
    bool found = false;
    for( size_t i = 0; i < sizeof( edges ) / sizeof( edges[0] ); i++ )
    {
        APPBARDATA abd;
        memset( &abd, 0, sizeof( abd ) );
        abd.cbSize = sizeof( abd );
        abd.uEdge = edges[i];
        abd.rc = mi.rcMonitor;
        /* per monitor from Windows 8; before, the primary monitor's only */
        bool bar = appBar( ABM_GETAUTOHIDEBAREX, &abd ) != 0;
        if( !bar && ( mi.dwFlags & MONITORINFOF_PRIMARY ) )
            bar = appBar( ABM_GETAUTOHIDEBAR, &abd ) != 0;
        if( !bar )
            continue;
        found = true;
        switch( edges[i] )
        {
            case ABE_LEFT:   client.left   = qMax( client.left, mi.rcMonitor.left + strip ); break;
            case ABE_TOP:    client.top    = qMax( client.top, mi.rcMonitor.top + strip ); break;
            case ABE_RIGHT:  client.right  = qMin( client.right, mi.rcMonitor.right - strip ); break;
            default:         client.bottom = qMin( client.bottom, mi.rcMonitor.bottom - strip ); break;
        }
    }
    return found;
}

bool MainInterfaceWin32::event( QEvent *e )
{
    /* setWindowFlags (always on top) recreates the native window */
    if( e->type() == QEvent::WinIdChange )
        updateCustomFrame( isFullScreen() );
    return MainInterface::event( e );
}

LRESULT MainInterfaceWin32::hitTest( HWND hwnd, LPARAM lParam )
{
    /* the native side and bottom frames answer for themselves */
    LRESULT hit = DefWindowProc( hwnd, WM_NCHITTEST, 0, lParam );
    if( hit != HTCLIENT )
        return hit;

    POINT pt = { GET_X_LPARAM( lParam ), GET_Y_LPARAM( lParam ) };
    ScreenToClient( hwnd, &pt );

    /* The top frame went with the caption: resize from a band as thick as
     * the side frames Windows drew, whatever DPI it drew them for */
    RECT wr, rc;
    POINT origin = { 0, 0 };
    if( !IsZoomed( hwnd ) && GetWindowRect( hwnd, &wr ) && GetClientRect( hwnd, &rc )
        && ClientToScreen( hwnd, &origin ) )
    {
        const LONG band = origin.x - wr.left;
        if( pt.y < band )
            return pt.x < band ? HTTOPLEFT : pt.x >= rc.right - band ? HTTOPRIGHT : HTTOP;
    }

    const QPoint pos = titleBar->mapFrom( this, QPoint( pt.x, pt.y ) / devicePixelRatioF() );
    if( titleBar->isHidden() || !titleBar->rect().contains( pos ) )
        return HTCLIENT;
    switch( titleBar->areaAt( pos ) )
    {
        case TitleBar::Caption:
            return HTCAPTION;
        case TitleBar::MaximizeButton:
            return HTMAXBUTTON; /* Windows 11 shows the snap layouts flyout */
        default:
            return HTCLIENT;
    }
}

MainInterfaceWin32::~MainInterfaceWin32()
{
    if( himl )
        ImageList_Destroy( himl );
    if(p_taskbl)
        p_taskbl->Release();
    CoUninitialize();
}

HWND MainInterfaceWin32::WinId( QWidget *w )
{
    if( w && w->windowHandle() )
        return static_cast<HWND>(QGuiApplication::platformNativeInterface()->
            nativeResourceForWindow("handle", w->windowHandle()));
    else
        return 0;
}

Q_GUI_EXPORT HBITMAP qt_pixmapToWinHBITMAP(const QPixmap &p, int hbitmapFormat = 0);

enum HBitmapFormat
{
    NoAlpha,
    PremultipliedAlpha,
    Alpha
};

void MainInterfaceWin32::createTaskBarButtons()
{
    /*Here is the code for the taskbar thumb buttons
    FIXME:We need pretty buttons in 16x16 px that are handled correctly by masks in Qt
    */
    /* TaskbarButtonCreated comes again whenever Windows recreates the
     * button (the frame change at start, an Explorer restart): the list,
     * the images and the connections are made once, the buttons each time */
    HRESULT hr;
    if( p_taskbl == NULL )
    {
        hr = CoInitializeEx( NULL, COINIT_APARTMENTTHREADED );
        if( FAILED(hr) )
            return;

        void *pv;
        hr = CoCreateInstance( CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER,
                               IID_ITaskbarList3, &pv);
        if( FAILED(hr) )
        {
            CoUninitialize();
            return;
        }

        p_taskbl = (ITaskbarList3 *)pv;
        p_taskbl->HrInit();

        int iconX = GetSystemMetrics(SM_CXSMICON);
        int iconY = GetSystemMetrics(SM_CYSMICON);
        himl = ImageList_Create( iconX /*cx*/, iconY /*cy*/, ILC_COLOR32 /*flags*/,
                                 4 /*cInitial*/, 0 /*cGrow*/);
        if( himl == NULL )
        {
            p_taskbl->Release();
            p_taskbl = NULL;
            CoUninitialize();
            return;
        }

        QPixmap img   = QPixmap(":/win7/prev.svg").scaled( iconX, iconY );
        QPixmap img2  = QPixmap(":/win7/pause.svg").scaled( iconX, iconY );
        QPixmap img3  = QPixmap(":/win7/play.svg").scaled( iconX, iconY );
        QPixmap img4  = QPixmap(":/win7/next.svg").scaled( iconX, iconY );
        QBitmap mask  = img.createMaskFromColor(Qt::transparent);
        QBitmap mask2 = img2.createMaskFromColor(Qt::transparent);
        QBitmap mask3 = img3.createMaskFromColor(Qt::transparent);
        QBitmap mask4 = img4.createMaskFromColor(Qt::transparent);

        if( -1 == ImageList_Add(himl, qt_pixmapToWinHBITMAP(img, PremultipliedAlpha), qt_pixmapToWinHBITMAP(mask)))
            msg_Err( p_intf, "%s ImageList_Add failed", "First" );
        if( -1 == ImageList_Add(himl, qt_pixmapToWinHBITMAP(img2, PremultipliedAlpha), qt_pixmapToWinHBITMAP(mask2)))
            msg_Err( p_intf, "%s ImageList_Add failed", "Second" );
        if( -1 == ImageList_Add(himl, qt_pixmapToWinHBITMAP(img3, PremultipliedAlpha), qt_pixmapToWinHBITMAP(mask3)))
            msg_Err( p_intf, "%s ImageList_Add failed", "Third" );
        if( -1 == ImageList_Add(himl, qt_pixmapToWinHBITMAP(img4, PremultipliedAlpha), qt_pixmapToWinHBITMAP(mask4)))
            msg_Err( p_intf, "%s ImageList_Add failed", "Fourth" );

        connect( THEMIM->getIM(), &InputManager::playingStatusChanged,
                 this, &MainInterfaceWin32::changeThumbbarButtons );
        connect( THEMIM, &MainInputManager::playlistItemAppended,
                this, &MainInterfaceWin32::playlistItemAppended );
        connect( THEMIM, &MainInputManager::playlistItemRemoved,
                this, &MainInterfaceWin32::playlistItemRemoved );
    }

    // Define an array of two buttons. These buttons provide images through an
    // image list and also provide tooltips.
    THUMBBUTTONMASK dwMask = THUMBBUTTONMASK(THB_BITMAP | THB_FLAGS);
    THUMBBUTTON thbButtons[3];

    thbButtons[0].dwMask = dwMask;
    thbButtons[0].iId = 0;
    thbButtons[0].iBitmap = 0;
    thbButtons[0].dwFlags = THEPL->items.i_size > 1 ? THBF_ENABLED : THBF_HIDDEN;

    thbButtons[1].dwMask = dwMask;
    thbButtons[1].iId = 1;
    thbButtons[1].iBitmap = 2;
    thbButtons[1].dwFlags = THEPL->items.i_size > 0 ? THBF_ENABLED : THBF_HIDDEN;

    thbButtons[2].dwMask = dwMask;
    thbButtons[2].iId = 2;
    thbButtons[2].iBitmap = 3;
    thbButtons[2].dwFlags = THEPL->items.i_size > 1 ? THBF_ENABLED : THBF_HIDDEN;

    hr = p_taskbl->ThumbBarSetImageList( WinId(this), himl );
    if( FAILED(hr) )
        msg_Err( p_intf, "%s failed with error %08lx", "ThumbBarSetImageList",
                 hr );
    else
    {
        hr = p_taskbl->ThumbBarAddButtons( WinId(this), 3, thbButtons);
        if( FAILED(hr) )
            msg_Err( p_intf, "%s failed with error %08lx",
                     "ThumbBarAddButtons", hr );
        else
            msg_Dbg( p_intf, "taskbar thumbnail buttons added" );
    }
    if( THEMIM->getIM()->playingStatus() == PLAYING_S )
        changeThumbbarButtons( THEMIM->getIM()->playingStatus() );
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainInterfaceWin32::nativeEventFilter(const QByteArray &, void *message, qintptr *result)
#else
bool MainInterfaceWin32::nativeEventFilter(const QByteArray &, void *message, long *result)
#endif
{
    MSG * msg = static_cast<MSG*>( message );

    /* The drawn caption: the native filter is application-wide, so only
     * the main window, never dialogs or the fullscreen controller */
    if( ( msg->message == WM_NCHITTEST || msg->message == WM_NCMOUSELEAVE
          || msg->message == WM_NCLBUTTONDOWN || msg->message == WM_NCLBUTTONDBLCLK
          || msg->message == WM_NCLBUTTONUP )
        && titleBar->hasCaptionButtons() && !isFullScreen() && msg->hwnd == WinId( this ) )
    {
        switch( msg->message )
        {
            case WM_NCHITTEST:
            {
                const LRESULT hit = hitTest( msg->hwnd, msg->lParam );
                titleBar->setMaximizeHovered( hit == HTMAXBUTTON );
                if( result )
                    *result = hit;
                return true;
            }
            case WM_NCMOUSELEAVE:
                titleBar->setMaximizeHovered( false );
                break;
            default:
                /* the maximise button is non-client for Windows: click it
                 * here, DefWindowProc would paint a classic button over it */
                if( msg->wParam != HTMAXBUTTON )
                    break;
                if( msg->message == WM_NCLBUTTONUP )
                    titleBar->toggleMaximized();
                if( result )
                    *result = 0;
                return true;
        }
    }

    /* Maximised: the client rect Qt's custom margins give (the caption cut
     * off, DefWindowProc's rect up to the window top), less the auto-hide
     * taskbar edges; without such a bar Qt keeps handling it */
    if( msg->message == WM_NCCALCSIZE && msg->wParam && titleBar->hasCaptionButtons()
        && !isFullScreen() && msg->hwnd == WinId( this ) && IsZoomed( msg->hwnd ) )
    {
        NCCALCSIZE_PARAMS *ncp = reinterpret_cast<NCCALCSIZE_PARAMS *>( msg->lParam );
        const NCCALCSIZE_PARAMS proposed = *ncp;
        const LRESULT res = DefWindowProc( msg->hwnd, msg->message, msg->wParam, msg->lParam );
        RECT client = ncp->rgrc[0];
        client.top = proposed.rgrc[0].top;
        if( leaveAutoHideEdges( proposed.rgrc[0], client ) )
        {
            ncp->rgrc[0] = client;
            if( result )
                *result = res;
            return true;
        }
        /* undo DefWindowProc: Qt runs it again */
        *ncp = proposed;
    }

    /* another monitor's dpi: Windows drew the frames anew, the caption
     * cut follows (after the move, not inside it) */
    if( msg->message == WM_DPICHANGED && msg->hwnd == WinId( this ) )
        QTimer::singleShot( 0, this, [this]() { updateCustomFrame( isFullScreen() ); } );

    if (msg->message == taskbar_wmsg)
    {
        //We received the taskbarbuttoncreated, now we can really create the buttons
        createTaskBarButtons();
    }

    /* Windows light/dark switch: sent to every top-level window, handle it once.
     * reload() only re-applies when the effective mode changed.
     * shortcut: only the main interface listens, so the skins2 dialog
     * provider keeps its start-up theme; restart it to follow, or hook
     * WM_SETTINGCHANGE in the dialogs provider if that ever matters. */
    if (msg->message == WM_SETTINGCHANGE && msg->hwnd == WinId(this) && msg->lParam
        && wcscmp(reinterpret_cast<LPCWSTR>(msg->lParam), L"ImmersiveColorSet") == 0)
        Theme::instance()->reload();
    /* shortcut: no reload on SPI_SETHIGHCONTRAST, Theme::reload() keeps the
     * high contrast state read at start; call it here once reload() re-reads
     * that state and rebuilds the palette for it */

    short cmd;
    bool handled = false;
    switch( msg->message )
    {
        case WM_COMMAND:
            if (HIWORD(msg->wParam) == THBN_CLICKED)
            {
                switch(LOWORD(msg->wParam))
                {
                    case 0:
                        THEMIM->prev();
                        break;
                    case 1:
                        THEMIM->togglePlayPause();
                        break;
                    case 2:
                        THEMIM->next();
                        break;
                }
                return true;
            }
            break;
        case WM_APPCOMMAND:
            cmd = GET_APPCOMMAND_LPARAM(msg->lParam);

            if( p_intf->p_sys->disable_volume_keys &&
                    (   cmd == APPCOMMAND_VOLUME_DOWN   ||
                        cmd == APPCOMMAND_VOLUME_UP     ||
                        cmd == APPCOMMAND_VOLUME_MUTE ) )
            {
                break;
            }

            handled = TRUE;

            switch(cmd)
            {
                case APPCOMMAND_MEDIA_PLAY_PAUSE:
                    THEMIM->togglePlayPause();
                    break;
                case APPCOMMAND_MEDIA_PLAY:
                    THEMIM->play();
                    break;
                case APPCOMMAND_MEDIA_PAUSE:
                    THEMIM->pause();
                    break;
                case APPCOMMAND_MEDIA_CHANNEL_DOWN:
                case APPCOMMAND_MEDIA_PREVIOUSTRACK:
                    THEMIM->prev();
                    break;
                case APPCOMMAND_MEDIA_CHANNEL_UP:
                case APPCOMMAND_MEDIA_NEXTTRACK:
                    THEMIM->next();
                    break;
                case APPCOMMAND_MEDIA_STOP:
                    THEMIM->stop();
                    break;
                case APPCOMMAND_MEDIA_RECORD:
                    THEAM->record();
                    break;
                case APPCOMMAND_VOLUME_DOWN:
                    THEAM->AudioDown();
                    break;
                case APPCOMMAND_VOLUME_UP:
                    THEAM->AudioUp();
                    break;
                case APPCOMMAND_VOLUME_MUTE:
                    THEAM->toggleMuteAudio();
                    break;
                case APPCOMMAND_MEDIA_FAST_FORWARD:
                    THEMIM->getIM()->faster();
                    break;
                case APPCOMMAND_MEDIA_REWIND:
                    THEMIM->getIM()->slower();
                    break;
                case APPCOMMAND_HELP:
                    THEDP->mediaInfoDialog();
                    break;
                case APPCOMMAND_OPEN:
                    THEDP->simpleOpenDialog();
                    break;
                default:
                     msg_Dbg( p_intf, "unknown APPCOMMAND = %d", cmd);
                     handled = false;
                     break;
            }
            if( result )
                *result = handled ? TRUE : FALSE;
            if( handled )
                return true;
            break;
    }
    return false;
}

void MainInterfaceWin32::setVideoFullScreen( bool fs )
{
    MainInterface::setVideoFullScreen( fs );
    if( !fs )
        changeThumbbarButtons( THEMIM->getIM()->playingStatus() );
}

void MainInterfaceWin32::toggleUpdateSystrayMenuWhenVisible(bool requestActivate)
{
    /* check if any visible window is above vlc in the z-order,
     * but ignore the ones always on top
     * and the ones which can't be activated */
    HWND winId;
    QWindow *window = windowHandle();
    winId = static_cast<HWND>(QGuiApplication::platformNativeInterface()->nativeResourceForWindow("handle", window));

    WINDOWINFO wi;
    HWND hwnd;
    wi.cbSize = sizeof( WINDOWINFO );
    for( hwnd = GetNextWindow( winId, GW_HWNDPREV );
            hwnd && ( !IsWindowVisible( hwnd ) || ( GetWindowInfo( hwnd, &wi ) &&
                                                    ( wi.dwExStyle&WS_EX_NOACTIVATE ) ) );
            hwnd = GetNextWindow( hwnd, GW_HWNDPREV ) )
    {
    }
    if( !hwnd || !GetWindowInfo( hwnd, &wi ) || (wi.dwExStyle&WS_EX_TOPMOST) )
        hide();
    else if( requestActivate )
        activateWindow();
}


void MainInterfaceWin32::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);

    /* A maximised window hangs over the monitor edges by its frame, which
     * is client area at the top now: keep the content in the work area */
    HWND hwnd = WinId( this );
    QMargins inset;
    if( titleBar->hasCaptionButtons() && hwnd && IsZoomed( hwnd ) )
    {
        MONITORINFO mi;
        mi.cbSize = sizeof( mi );
        RECT cr;
        POINT origin = { 0, 0 };
        if( GetMonitorInfo( MonitorFromWindow( hwnd, MONITOR_DEFAULTTONEAREST ), &mi )
            && GetClientRect( hwnd, &cr ) && ClientToScreen( hwnd, &origin ) )
        {
            OffsetRect( &cr, origin.x, origin.y );
            const qreal dpr = devicePixelRatioF();
            inset = QMargins( qRound( qMax( 0L, mi.rcWork.left - cr.left ) / dpr ),
                              qRound( qMax( 0L, mi.rcWork.top - cr.top ) / dpr ),
                              qRound( qMax( 0L, cr.right - mi.rcWork.right ) / dpr ),
                              qRound( qMax( 0L, cr.bottom - mi.rcWork.bottom ) / dpr ) );
        }
    }
    setContentsMargins( inset );

    /*
     * Detects if window placement is not in its normal position (ex: win7 aero snap)
     * This function compares the normal position (non snapped) to the current position.
     * The current position is translated from screen referential to workspace referential
     * to workspace referential
     */
    b_isWindowTiled = false;
    HWND winHwnd = WinId( this );

    WINDOWPLACEMENT windowPlacement;
    windowPlacement.length = sizeof( windowPlacement );
    if ( GetWindowPlacement( winHwnd, &windowPlacement ) == 0 )
        return;

    if ( windowPlacement.showCmd != SW_SHOWNORMAL )
        return;

    HMONITOR monitor = MonitorFromWindow( winHwnd, MONITOR_DEFAULTTONEAREST );

    MONITORINFO monitorInfo;
    monitorInfo.cbSize = sizeof( monitorInfo );
    if ( GetMonitorInfo( monitor, &monitorInfo )  == 0 )
        return;

    RECT windowRect;
    if ( GetWindowRect( winHwnd, &windowRect ) == 0 )
        return;

    OffsetRect( &windowRect,
                monitorInfo.rcMonitor.left - monitorInfo.rcWork.left ,
                monitorInfo.rcMonitor.top - monitorInfo.rcWork.top );

    b_isWindowTiled = ( EqualRect( &windowPlacement.rcNormalPosition, &windowRect ) == 0 );
}

void MainInterfaceWin32::reloadPrefs()
{
    p_intf->p_sys->disable_volume_keys = var_InheritBool( p_intf, "qt-disable-volume-keys" );
    MainInterface::reloadPrefs();
}

void MainInterfaceWin32::playlistItemAppended( int, int )
{
    changeThumbbarButtons( THEMIM->getIM()->playingStatus() );
}

void MainInterfaceWin32::playlistItemRemoved( int )
{
    changeThumbbarButtons( THEMIM->getIM()->playingStatus() );
}

void MainInterfaceWin32::changeThumbbarButtons( int i_status )
{
    if( p_taskbl == NULL )
        return;

    // Define an array of three buttons. These buttons provide images through an
    // image list and also provide tooltips.
    THUMBBUTTONMASK dwMask = THUMBBUTTONMASK(THB_BITMAP | THB_FLAGS);

    THUMBBUTTON thbButtons[3];
    //prev
    thbButtons[0].dwMask = dwMask;
    thbButtons[0].iId = 0;
    thbButtons[0].iBitmap = 0;
    thbButtons[0].dwFlags = THEPL->items.i_size > 1 ? THBF_ENABLED : THBF_HIDDEN;

    //play/pause
    thbButtons[1].dwMask = dwMask;
    thbButtons[1].iId = 1;
    thbButtons[1].dwFlags = THBF_ENABLED;

    //next
    thbButtons[2].dwMask = dwMask;
    thbButtons[2].iId = 2;
    thbButtons[2].iBitmap = 3;
    thbButtons[2].dwFlags = THEPL->items.i_size > 1 ? THBF_ENABLED : THBF_HIDDEN;

    switch( i_status )
    {
        case OPENING_S:
        case PLAYING_S:
            {
                thbButtons[1].iBitmap = 1;
                break;
            }
        case END_S:
        case PAUSE_S:
        case ERROR_S:
            {
                thbButtons[1].iBitmap = 2;
                break;
            }
        default:
            return;
    }

    HRESULT hr =  p_taskbl->ThumbBarUpdateButtons(WinId(this), 3, thbButtons);

    if(S_OK != hr)
        msg_Err( p_intf, "ThumbBarUpdateButtons failed with error %08lx", hr );

    // If a video is playing, let the vout handle the thumbnail.
    if( !videoWidget || !THEMIM->getIM()->hasVideo() )
    {
        hr = p_taskbl->SetThumbnailClip(WinId(this), NULL);
        if(S_OK != hr)
            msg_Err( p_intf, "SetThumbnailClip failed with error %08lx", hr );
    }
}
