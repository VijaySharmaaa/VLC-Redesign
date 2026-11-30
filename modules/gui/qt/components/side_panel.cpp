/*****************************************************************************
 * side_panel.cpp : a panel docked at the right of the content, a drawer at XS
 *****************************************************************************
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

#include "components/side_panel.hpp"
#include "components/overlay_host.hpp"
#include "util/theme.hpp"
#include "util/qvlcframe.hpp"

#include <QBoxLayout>
#include <QDialog>
#include <QLinearGradient>
#include <QPainter>
#include <QVariantAnimation>

#ifdef _WIN32
# include <windows.h>
#endif

using namespace RedesignTokens;

SidePanel::SidePanel( QBoxLayout *_dock, QWidget *over )
    : QWidget( _dock ? _dock->parentWidget() : NULL ), dock( _dock ),
      dockParent( _dock ? _dock->parentWidget() : NULL ), content( NULL ), slide( NULL ),
      drawer( false ), host( NULL ), fullWidth( 0 ), shownWidth( 0 ), heldBack( false )
{
    hide();
    content = new QWidget( this );
    if( !dock )
        return;

    dockParent->window()->installEventFilter( this );

    /* the drawer's shadow is see-through; paintEvent fills the panel */
    setAttribute( Qt::WA_TranslucentBackground );
    dock->addWidget( this );

    host = new OverlayHost( over, this );
    connect( host, &OverlayHost::changed, this, &SidePanel::place );

    slide = new QVariantAnimation( this );
    slide->setEasingCurve( OverlayWindow::enterCurve() );
    connect( slide, &QVariantAnimation::valueChanged, this,
             [this]( const QVariant &v ) { setShownWidth( v.toInt() ); } );
}

bool SidePanel::setDocked( bool toDrawer, int width )
{
    fullWidth = width;
    const bool changed = toDrawer != drawer;
    if( changed )
    {
        const bool shown = isVisible();
        /* the panel moves, never the video: its native window stays put */
        drawer = toDrawer;
        if( drawer )
        {
            dock->removeWidget( this );
            setParent( dockParent->window(),
                       Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint );
            /* the docked fixed width would clamp the drawer's geometry */
            setMinimumWidth( 0 );
            setMaximumWidth( QWIDGETSIZE_MAX );
        }
        else
        {
            /* Qt::Widget drops the drawer's FramelessWindowHint: with it, a
             * native child of an alpha (translucent) format is flushed as a
             * layered window, which a child cannot be: it stays blank */
            setParent( dockParent, Qt::Widget );
            dock->addWidget( this );
        }
        if( shown )
            show();   /* setParent() hides */
    }
    slide->stop();
    setShownWidth( fullWidth );
    return changed;
}

void SidePanel::setVisible( bool visible )
{
    heldBack = visible && drawer && !dockParent->window()->isVisible();
    QWidget::setVisible( visible && !heldBack );
}

bool SidePanel::eventFilter( QObject *obj, QEvent *e )
{
    /* not a minimised window's (spontaneous): Windows hides and shows the
     * owned windows with it */
    if( drawer && obj == dockParent->window() && !e->spontaneous() )
    {
        if( e->type() == QEvent::Hide && isVisible() )
        {
            hide();
            heldBack = true;
        }
        else if( e->type() == QEvent::Show && heldBack )
            show();
    }
    return QWidget::eventFilter( obj, e );
}

/* Every z-order change of the drawer (its show, the raise() and the
 * activation that give it the keys, a click on it) put it above the
 * dialogs open over the main window */
bool SidePanel::nativeEvent( const QByteArray &type, void *message, long *result )
{
#ifdef _WIN32
    const MSG *msg = static_cast<MSG *>( message );
    if( drawer && msg->message == WM_WINDOWPOSCHANGED )
    {
        const WINDOWPOS *pos = reinterpret_cast<const WINDOWPOS *>( msg->lParam );
        if( !( pos->flags & SWP_NOZORDER ) || ( pos->flags & SWP_SHOWWINDOW ) )
            keepDialogsAbove();
        /* the overlays centre on what the drawer leaves of the video */
        if( pos->flags & ( SWP_SHOWWINDOW | SWP_HIDEWINDOW ) )
            foreach( OverlayHost *h, parentWidget()->findChildren<OverlayHost *>() )
                h->refresh();
    }
#endif
    return QWidget::nativeEvent( type, message, result );
}

/* The drawer, a panel of the main window, must not cover the windows open
 * over it (Errors, Go to Time, Preferences, Media Information...): those
 * between it and the main window move back above it, in their order, right
 * under whatever was above it: never above another application's window,
 * and nothing is activated. The overlays stay under the drawer. */
void SidePanel::keepDialogsAbove()
{
#ifdef _WIN32
    const HWND self = reinterpret_cast<HWND>( winId() );
    const HWND owner = GetWindow( self, GW_OWNER );
    QList<HWND> dialogs;   /* the top one first */
    for( HWND h = GetWindow( self, GW_HWNDNEXT ); h != NULL && h != owner;
         h = GetWindow( h, GW_HWNDNEXT ) )
    {
        QWidget *w = IsWindowVisible( h ) ? QWidget::find( reinterpret_cast<WId>( h ) ) : NULL;
        if( qobject_cast<QDialog *>( w ) || dynamic_cast<QVLCFrame *>( w )
         || dynamic_cast<QVLCMW *>( w ) )
            dialogs << h;
    }
    foreach( HWND h, dialogs )
    {
        const HWND above = GetWindow( self, GW_HWNDPREV );
        /* after a topmost window (the taskbar) a dialog would turn topmost */
        const bool top = !above || ( GetWindowLong( above, GWL_EXSTYLE ) & WS_EX_TOPMOST );
        SetWindowPos( h, top ? HWND_TOP : above, 0, 0, 0, 0,
                      SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER );
    }
#endif
}

void SidePanel::slideIn()
{
    slide->stop();
    const int ms = Theme::instance()->duration( Theme::PanelSlide );
    setShownWidth( ms ? 0 : fullWidth );
    if( ms )
    {
        slide->setDuration( ms );
        slide->setStartValue( 0 );
        slide->setEndValue( fullWidth );
        slide->start();
    }
}

void SidePanel::setShownWidth( int w )
{
    shownWidth = w;
    if( !drawer )
        setFixedWidth( w );
    else
    {
        place();
        content->move( sheetLeft(), 0 );
        update();
    }
}

int SidePanel::shadowWidth() const
{
    return drawer ? Theme::instance()->px( Playlist::DrawerShadow ) : 0;
}

/* The drawer: over the right of the target, the shadow to its left. It
 * keeps its full size while it slides, the sheet moving inside it: a
 * translucent window resized on every step showed its last picture at the
 * new size, with a black strip, until it was painted again. */
void SidePanel::place()
{
    if( !drawer )
        return;
    const QRect target = host->targetRect();
    const int w = fullWidth + shadowWidth();
    /* shortcut: always on the right, as in a left-to-right layout; mirror
     * it with the dock once right-to-left layouts are checked */
    setGeometry( target.right() + 1 - w, target.top(), w, target.height() );
}

/* the sheet's left edge: docked, the panel is only as wide as it shows */
int SidePanel::sheetLeft() const
{
    return drawer ? width() - shownWidth : 0;
}

void SidePanel::resizeEvent( QResizeEvent * )
{
    if( dock )
        content->setGeometry( sheetLeft(), 0, fullWidth, height() );
}

void SidePanel::paintSheet( QPainter &p, const QRect &sheet )
{
    p.fillRect( sheet, Theme::instance()->color( Theme::Panel ) );
}

void SidePanel::paintEvent( QPaintEvent * )
{
    Theme *t = Theme::instance();
    QPainter p( this );
    const int s = shadowWidth();
    const int x = sheetLeft();
    if( s )
    {
        /* shortcut: a linear ramp for the prototype's 50 px blur */
        QLinearGradient ramp( x - s, 0, x, 0 );
        ramp.setColorAt( 0, Qt::transparent );
        ramp.setColorAt( 1, QColor::fromRgba( Playlist::DrawerShadowColor ) );
        p.fillRect( x - s, 0, s, height(), ramp );
    }
    paintSheet( p, QRect( x, 0, width() - x, height() ) );
    /* the hairline towards the content */
    if( dock )
        p.fillRect( x, 0, Size::Hairline, height(), t->ink( InkAlpha::Divider ) );
}
