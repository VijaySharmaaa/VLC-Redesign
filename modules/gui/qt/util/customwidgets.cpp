/*****************************************************************************
 * customwidgets.cpp: Custom widgets
 ****************************************************************************
 * Copyright (C) 2006-2011 the VideoLAN team
 * Copyright (C) 2004 Daniel Molkentin <molkentin@kde.org>
 * $Id$
 *
 * Authors: Clément Stenac <zorglub@videolan.org>
 * The "ClickLineEdit" control is based on code by  Daniel Molkentin
 * <molkentin@kde.org> for libkdepim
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

#include "customwidgets.hpp"
#include "util/theme.hpp"

#include <QtMath>  // for wheel deadzone calculation
#include <QAccessible>
#include <QAccessibleObject>
#include <QAbstractItemView>
#include <QListView>
#include <QTreeView>
#include <QPainter>
#include <QRect>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QApplication>
#include <QKeySequence>
#include <QHelpEvent>
#include <QToolTip>
#include <QStyle>
#include <QLocale>
#include <QFrame>
#include <QBoxLayout>
#include <QComboBox>
#include <QLineEdit>
#include <vlc_actions.h>

#define SPINNER_SIZE 32

QFramelessButton::QFramelessButton( QWidget *parent )
                    : QPushButton( parent )
{
    setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Preferred );
}

void QFramelessButton::paintEvent( QPaintEvent * )
{
    QPainter painter( this );
    icon().paint(&painter, QRect( 0, 0, width(), height()));

}

QElidingLabel::QElidingLabel( const QString &s, Qt::TextElideMode mode, QWidget * parent )
                 : QLabel( s, parent ), elideMode( mode )
{ }

void QElidingLabel::setElideMode( Qt::TextElideMode mode )
{
    elideMode = mode;
    repaint();
}

void QElidingLabel::paintEvent( QPaintEvent * )
{
    QPainter p( this );
    int space = frameWidth() + margin();
    QRect r = rect().adjusted( space, space, -space, -space );
    /* centred on the capitals, not the line box (whose descender room put
     * the text low beside an icon), as every other label (ThemeStyle) */
    const Theme *t = Theme::instance();
    if( t && ( alignment() & Qt::AlignVCenter ) )
        r.translate( 0, -t->textNudge( font() ) );
    p.drawText( r, fontMetrics().elidedText( text(), elideMode, r.width() ), alignment() );
}

QString QVLCDebugLevelSpinBox::textFromValue( int v ) const
{
    QString const texts[] = {
    /* Note that min level 0 is 'errors' in Qt Ui
       FIXME: fix debug levels accordingly to documentation */
    /*  qtr("infos"),*/
        qtr("errors"),
        qtr("warnings"),
        qtr("debug")
    };
    if ( v < 0 ) v = 0;
    if ( v >= 2 ) v = 2;

    return QString( "%1 (%2)" ).arg( v ).arg( texts[v] );
}

VLCQDial::VLCQDial( QWidget *parent ) : QDial( parent )
{

}

void VLCQDial::paintEvent( QPaintEvent *event )
{
    QDial::paintEvent( event );
    QPainter painter( this );
    painter.setPen( QPen( palette().color( QPalette::WindowText ) ) );
    float radius = 0.5 * 0.707106 * qMin( size().width(), size().height() );
    painter.drawText( QRectF( rect().center().x() + radius,
                              rect().center().y() + radius,
                              size().width(),
                              size().height() ),
                      0, QString::number( value() ), 0 );
    painter.end();
}

/***************************************************************************
 * Hotkeys converters
 ***************************************************************************/
int qtKeyModifiersToVLC( const QInputEvent* e )
{
    int i_keyModifiers = 0;
    if( e->modifiers() & Qt::ShiftModifier ) i_keyModifiers |= KEY_MODIFIER_SHIFT;
    if( e->modifiers() & Qt::AltModifier ) i_keyModifiers |= KEY_MODIFIER_ALT;
    if( e->modifiers() & Qt::ControlModifier ) i_keyModifiers |= KEY_MODIFIER_CTRL;
    if( e->modifiers() & Qt::MetaModifier ) i_keyModifiers |= KEY_MODIFIER_META;
    return i_keyModifiers;
}

typedef struct
{
    int      qt;
    uint32_t vlc;
} vlc_qt_key_t;

static const vlc_qt_key_t keys[] =
{
    { Qt::Key_Escape,                KEY_ESC },
    { Qt::Key_Tab,                   '\t', },
    // Qt::Key_Backtab
    { Qt::Key_Backspace,             '\b' },
    { Qt::Key_Return,                '\r' },
    { Qt::Key_Enter,                 '\r' }, // numeric pad
    { Qt::Key_Insert,                KEY_INSERT },
    { Qt::Key_Delete,                KEY_DELETE },
    { Qt::Key_Pause,                 KEY_PAUSE },
    { Qt::Key_Print,                 KEY_PRINT },
    // Qt::Key_SysReq
    // Qt::Key_Clear
    { Qt::Key_Home,                  KEY_HOME },
    { Qt::Key_End,                   KEY_END },
    { Qt::Key_Left,                  KEY_LEFT },
    { Qt::Key_Up,                    KEY_UP },
    { Qt::Key_Right,                 KEY_RIGHT },
    { Qt::Key_Down,                  KEY_DOWN },
    { Qt::Key_PageUp,                KEY_PAGEUP },
    { Qt::Key_PageDown,              KEY_PAGEDOWN },
    // Qt::Key_Shift
    // Qt::Key_Control
    // Qt::Key_Meta
    // Qt::Key_Alt
    // Qt::Key_CapsLock
    // Qt::Key_NumLock
    // Qt::Key_ScrollLock
    /* F1 - F35 - Qt goes to F35, VLC stops at F12 */
    { Qt::Key_F1,                    KEY_F1 },
    { Qt::Key_F2,                    KEY_F2 },
    { Qt::Key_F3,                    KEY_F3 },
    { Qt::Key_F4,                    KEY_F4 },
    { Qt::Key_F5,                    KEY_F5 },
    { Qt::Key_F6,                    KEY_F6 },
    { Qt::Key_F7,                    KEY_F7 },
    { Qt::Key_F8,                    KEY_F8 },
    { Qt::Key_F9,                    KEY_F9 },
    { Qt::Key_F10,                   KEY_F10 },
    { Qt::Key_F11,                   KEY_F11 },
    { Qt::Key_F12,                   KEY_F12 },
    // Qt::Key_Super_L
    // Qt::Key_Super_R
    { Qt::Key_Menu,                  KEY_MENU },
    // Qt::Key_Hyper_L
    // Qt::Key_Hyper_R
    // Qt::Key_Help
    // Qt::Key_Direction_L
    // Qt::Key_Direction_R

    // Qt::Key_Multi_key
    // Qt::Key_Codeinput
    // Qt::Key_SingleCandidate
    // Qt::Key_MultipleCandidate
    // Qt::Key_PreviousCandidate
    // Qt::Key_Mode_switch
    // Qt::Key_Kanji
    // Qt::Key_Muhenkan
    // Qt::Key_Henkan
    // Qt::Key_Romaji
    // Qt::Key_Hiragana
    // Qt::Key_Katakana
    // Qt::Key_Hiragana_Katakana
    // Qt::Key_Zenkaku
    // Qt::Key_Hankaku
    // Qt::Key_Zenkaku_Hankaku
    // Qt::Key_Touroku
    // Qt::Key_Massyo
    // Qt::Key_Kana_Lock
    // Qt::Key_Kana_Shift
    // Qt::Key_Eisu_Shift
    // Qt::Key_Eisu_toggle
    // Qt::Key_Hangul
    // Qt::Key_Hangul_Start
    // Qt::Key_Hangul_End
    // Qt::Key_Hangul_Hanja
    // Qt::Key_Hangul_Jamo
    // Qt::Key_Hangul_Romaja
    // Qt::Key_Hangul_Jeonja
    // Qt::Key_Hangul_Banja
    // Qt::Key_Hangul_PreHanja
    // Qt::Key_Hangul_PostHanja
    // Qt::Key_Hangul_Special
    // Qt::Key_Dead_Grave
    // Qt::Key_Dead_Acute
    // Qt::Key_Dead_Circumflex
    // Qt::Key_Dead_Tilde
    // Qt::Key_Dead_Macron
    // Qt::Key_Dead_Breve
    // Qt::Key_Dead_Abovedot
    // Qt::Key_Dead_Diaeresis
    // Qt::Key_Dead_Abovering
    // Qt::Key_Dead_Doubleacute
    // Qt::Key_Dead_Caron
    // Qt::Key_Dead_Cedilla
    // Qt::Key_Dead_Ogonek
    // Qt::Key_Dead_Iota
    // Qt::Key_Dead_Voiced_Sound
    // Qt::Key_Dead_Semivoiced_Sound
    // Qt::Key_Dead_Belowdot
    // Qt::Key_Dead_Hook
    // Qt::Key_Dead_Horn
    { Qt::Key_Back,                  KEY_BROWSER_BACK },
    { Qt::Key_Forward,               KEY_BROWSER_FORWARD },
    { Qt::Key_Stop,                  KEY_BROWSER_STOP },
    { Qt::Key_Refresh,               KEY_BROWSER_REFRESH },
    { Qt::Key_VolumeDown,            KEY_VOLUME_DOWN },
    { Qt::Key_VolumeMute,            KEY_VOLUME_MUTE },
    { Qt::Key_VolumeUp,              KEY_VOLUME_UP },
    // Qt::Key_BassBoost
    // Qt::Key_BassUp
    // Qt::Key_BassDown
    // Qt::Key_TrebleUp
    // Qt::Key_TrebleDown
    { Qt::Key_MediaPlay,             KEY_MEDIA_PLAY_PAUSE },
    { Qt::Key_MediaStop,             KEY_MEDIA_STOP },
    { Qt::Key_MediaPrevious,         KEY_MEDIA_PREV_TRACK },
    { Qt::Key_MediaNext,             KEY_MEDIA_NEXT_TRACK },
    // Qt::Key_MediaRecord
    { Qt::Key_HomePage,              KEY_BROWSER_HOME },
    { Qt::Key_Favorites,             KEY_BROWSER_FAVORITES },
    { Qt::Key_Search,                KEY_BROWSER_SEARCH },
    // Qt::Key_Standby
    // Qt::Key_OpenUrl
    // Qt::Key_LaunchMail
    // Qt::Key_LaunchMedia
    /* Qt::Key_Launch0 through Qt::Key_LaunchF */
    /* ... */
    { Qt::Key_Reload,                KEY_BROWSER_REFRESH },
};

static int keycmp( const void *a, const void *b )
{
    const int *q = (const int *)a;
    const vlc_qt_key_t *m = (const vlc_qt_key_t *)b;

    return *q - m->qt;
}

int qtEventToVLCKey( const QKeyEvent *e )
{
    int qtk = e->key();
    uint32_t i_vlck = 0;

    if( qtk <= 0xff )
    {
        /* VLC and X11 use lowercase whereas Qt uses uppercase, this
         * method should be equal to towlower in case of latin1 */
        if( qtk >= 'A' && qtk <= 'Z' ) i_vlck = qtk+32;
        else if( qtk >= 0xC0 && qtk <= 0xDE && qtk != 0xD7) i_vlck = qtk+32;
        else i_vlck = qtk;
    }
    else
    {
        const vlc_qt_key_t *map;

        map = (const vlc_qt_key_t *)
              bsearch( &qtk, (const void *)keys, sizeof(keys)/sizeof(keys[0]),
                       sizeof(*keys), keycmp );
        if( map != NULL )
            i_vlck = map->vlc;
    }

    /* Handle modifiers */
    i_vlck |= qtKeyModifiersToVLC( e );
    return i_vlck;
}

int qtWheelEventToVLCKey( const QWheelEvent *e )
{
    const qreal v_cos_deadzone = 0.45; // ~63 degrees
    const qreal h_cos_deadzone = 0.95; // ~15 degrees

    int i_vlck = qtKeyModifiersToVLC(e);  // Handle modifiers

    QPoint p = e->angleDelta();
    if (!p.isNull())
    {
        qreal cos = qFabs(p.x())/qSqrt(qPow(p.x(), 2) + qPow(p.y(), 2));

        if (cos < v_cos_deadzone)
        {
            if (p.y() > 0) i_vlck |= KEY_MOUSEWHEELUP;
            else           i_vlck |= KEY_MOUSEWHEELDOWN;
        }
        else if (cos > h_cos_deadzone)
        {
            if (p.x() > 0) i_vlck |= KEY_MOUSEWHEELLEFT;
            else           i_vlck |= KEY_MOUSEWHEELRIGHT;
        }
    }

    return i_vlck;
}

QString timeString( int64_t secs )
{
    secs = qMax<int64_t>( 0, secs );
    const int s = secs % 60, m = secs / 60 % 60;
    const int64_t h = secs / 3600;
    return h ? QString( "%1:%2:%3" ).arg( h ).arg( m, 2, 10, QChar( '0' ) ).arg( s, 2, 10, QChar( '0' ) )
             : QString( "%1:%2" ).arg( m ).arg( s, 2, 10, QChar( '0' ) );
}

QString positionText( float pos, int64_t time, int length, const QString &pattern )
{
    if( pos < 0.f )
        return QString();
    const QString now = timeString( time / CLOCK_FREQ );
    return length > 0 ? pattern.arg( now, timeString( length ) ) : now;
}

QString rateText( float rate )
{
    return QLocale().toString( rate, 'f', 2 ) + QChar( 0x00D7 );
}

QString VLCKeyToString( unsigned val, bool locale )
{
    char *base = vlc_keycode2str (val, locale);
    if (base == NULL)
        return qtr( "Unset" );

    QString r = qfu( base );

    free( base );
    return r;
}

QString hotkeyText( intf_thread_t *p_intf, const char *id )
{
    if( !id || !*id )
        return QString();
    if( strncmp( id, "key-", 4 ) )
    {
        /* translated as the menu does (qtr( MENU_KEY_PLAYLIST )); a key
         * name's own translation (French "Esc") does not parse: as is */
        QKeySequence seq( qtr( id ) );
        if( seq.isEmpty() || ( seq[0] & ~Qt::KeyboardModifierMask ) == Qt::Key_unknown )
            seq = QKeySequence( QString::fromUtf8( id ) );
        return seq.toString( QKeySequence::NativeText );
    }
    QString text;
    char *psz = var_InheritString( p_intf, id );
    if( psz )
    {
        char *tab = strchr( psz, '\t' );
        if( tab )
            *tab = '\0';
        const uint_fast32_t key = vlc_str2keycode( psz );
        if( key != KEY_UNSET )
            text = VLCKeyToString( key, true );
        free( psz );
    }
    /* "J", "Shift+R", as on the key */
    const int plus = text.lastIndexOf( '+' );
    if( text.length() - plus == 2 )
        text[plus + 1] = text[plus + 1].toUpper();
    return text;
}

QString withHotkey( intf_thread_t *p_intf, const QString &label, const char *id )
{
    const QString key = hotkeyText( p_intf, id );
    return key.isEmpty() ? label : qtr( "%1 (%2)" ).arg( label, key );
}

namespace {
class HotkeyFilter : public QObject
{
public:
    HotkeyFilter( intf_thread_t *_p_intf, QWidget *w ) : QObject( w ), p_intf( _p_intf ) {}

    bool eventFilter( QObject *obj, QEvent *e ) Q_DECL_OVERRIDE
    {
        QWidget *w = static_cast<QWidget *>( obj );
        switch( e->type() )
        {
        case QEvent::Polish:
        case QEvent::FocusIn:
        case QEvent::Enter:
        {
            /* for screen readers, as the tooltip shows it; again on focus
             * and hover, before it is read */
            const QString key = hotkeyText( p_intf, id( w ).constData() );
            if( w->accessibleDescription() != key )
                w->setAccessibleDescription( key );
            break;
        }
        case QEvent::ToolTip:
            if( w->toolTip().isEmpty() )
                break;
            QToolTip::showText( static_cast<QHelpEvent *>( e )->globalPos(),
                                withHotkey( p_intf, w->toolTip(), id( w ).constData() ), w );
            return true;
        default:
            break;
        }
        return false;
    }

private:
    static QByteArray id( const QWidget *w ) { return w->property( "hotkey" ).toByteArray(); }
    intf_thread_t *p_intf;
};
}

void watchHotkey( intf_thread_t *p_intf, QWidget *w )
{
    w->installEventFilter( new HotkeyFilter( p_intf, w ) );
}

void setStyleProperty( QWidget *w, const char *name, const QVariant &value )
{
    if( w->property( name ) == value )
        return;
    w->setProperty( name, value );
    w->style()->unpolish( w );
    w->style()->polish( w );
}

/* Animated Icon implementation */
SpinningIcon::SpinningIcon( QWidget *parent ) : QLabel( parent )
{
    QList<QString> frames;
    frames << ":/util/wait1.svg";
    frames << ":/util/wait2.svg";
    frames << ":/util/wait3.svg";
    frames << ":/util/wait4.svg";
    animator = new PixmapAnimator( this, frames, SPINNER_SIZE, SPINNER_SIZE );
    connect( animator, &PixmapAnimator::pixmapReady, this, &SpinningIcon::setPixmap );
    connect( animator, &PixmapAnimator::pixmapReady, this, QOverload<>::of(&SpinningIcon::repaint) );
    setScaledContents( true );
    setFixedSize( 16, 16 );
    animator->setCurrentTime( 0 );
}

QToolButtonExt::QToolButtonExt(QWidget *parent, int ms )
    : QToolButton( parent ),
      shortClick( false ),
      longClick( false )
{
    setAutoRepeat( true );
    /* default to twice the doubleclick delay */
    setAutoRepeatDelay( ( ms > 0 )? ms : 2 * QApplication::doubleClickInterval() );
    setAutoRepeatInterval( 100 );
    connect( this, &QToolButtonExt::released, this, &QToolButtonExt::releasedSlot );
    connect( this, &QToolButtonExt::clicked, this, &QToolButtonExt::clickedSlot );
}

/* table illustrating the different scenarios and the events generated
 * ====================
 *
 *  event     isDown()
 *
 *  released  false   }
 *  clicked   false   }= short click
 *
 *  released  false    = cancelled click (mouse released outside of button area,
 *                                        before long click delay kicks in)
 *
 *  released  true    }
 *  clicked   true    }= long click (multiple of these generated)
 *  released  false    = stop long click (mouse released / moved outside of
 *                                        button area)
 * (clicked   false)   = stop long click (additional event if mouse released
 *                                        inside of button area)
 */

void QToolButtonExt::releasedSlot()
{
    if( isDown() )
    {
        // we are beginning a long click
        longClick = true;
        shortClick = false;
    }
    else
    {
        if( longClick )
        {
            // we are stopping a long click
            longClick = false;
            shortClick = false;
        }
        else
        {
            // we are generating a short click
            longClick = false;
            shortClick = true;
        }
    }
}

void QToolButtonExt::clickedSlot()
{
    if( longClick )
        emit longClicked();
    else if( shortClick )
        emit shortClicked();
}

YesNoCheckBox::YesNoCheckBox( QWidget *parent ) : QCheckBox( parent )
{
    setEnabled( false );
    auto updateStyle = [this]() {
        setStyleSheet("\
                  QCheckBox::indicator:unchecked:hover,\
                  QCheckBox::indicator:unchecked {\
                      image: url(:/toolbar/clear.svg);\
                  }\
                  QCheckBox::indicator:checked:hover,\
                  QCheckBox::indicator:checked {\
                      image: url(:/valid.svg);\
                  }\
        ");
    };
    updateStyle();
//same as Qt::AA_UseStyleSheetPropagationInWidgetStyles
#if !HAS_QT57
    connect(qApp, &QApplication::paletteChanged, this, [updateStyle](){
        updateStyle();
    });
#endif
}

Qt::Orientations WheelToVLCConverter::getWheelOrientation(int x, int y)
{
    const qreal v_cos_deadzone = 0.45; // ~63 degrees
    const qreal h_cos_deadzone = 0.95; // ~15 degrees

    if (x == 0 && y == 0)
        return Qt::Orientations{};

    qreal cos = qFabs(x)/qSqrt(x*x + y*y);
    if (cos < v_cos_deadzone)
        return Qt::Vertical;
    else if (cos > h_cos_deadzone)
        return Qt::Horizontal;
    return Qt::Orientations{};
}

void WheelToVLCConverter::wheelEvent( const QWheelEvent* e )
{
    if (!e)
        return;

    const int deltaPerStep = QWheelEvent::DefaultDeltasPerStep;

    if (e->modifiers() != m_modifiers)
    {
        m_scrollAmount = {};
        m_modifiers = e->modifiers();
    }
    if (e->buttons() != m_buttons)
    {
        m_scrollAmount = {};
        m_buttons = e->buttons();
    }

    QPoint p = e->angleDelta();
#if HAS_QT57
    if (e->inverted())
    {
        const Qt::Orientations preliminaryOrientation = getWheelOrientation(p.x(), p.y());
        if (preliminaryOrientation == Qt::Vertical)
            p.setY(-p.y());
        else if (preliminaryOrientation == Qt::Horizontal)
            p.setX(-p.x());
    }
#endif
    p += m_scrollAmount;

    if (p.isNull())
        return;

    int i_vlck = qtKeyModifiersToVLC(e);  // Handle modifiers
    Qt::Orientations orientation = getWheelOrientation(p.x(), p.y());
    if (orientation == Qt::Vertical && qAbs(p.y()) >= deltaPerStep)
    {
        if (p.y() > 0)
            i_vlck |= KEY_MOUSEWHEELUP;
        else
            i_vlck |= KEY_MOUSEWHEELDOWN;

        const int steps = p.y() / deltaPerStep;

        emit wheelUpDown(steps, e->modifiers());
        //in practice this will emit once
        for (int i = 0; i < qAbs(steps); i++)
            emit vlcWheelKey(i_vlck);

        m_scrollAmount.setX(0);
        m_scrollAmount.setY(p.y() % deltaPerStep);

    }
    else if (orientation == Qt::Horizontal && qAbs(p.x()) >= deltaPerStep)
    {
        if (p.x() > 0)
            i_vlck |= KEY_MOUSEWHEELLEFT;
        else
            i_vlck |= KEY_MOUSEWHEELRIGHT;

        const int steps = p.x() / deltaPerStep;

        emit wheelLeftRight(steps, e->modifiers());
        //in practice this will emit once
        for (int i = 0; i < qAbs(steps); i++)
            emit vlcWheelKey(i_vlck);

        m_scrollAmount.setY(0);
        m_scrollAmount.setX(p.x() % deltaPerStep);
    }
    else
    {
        m_scrollAmount = p;
    }
}

QFrame *cardRow( QLabel *title, const QString &desc, const QList<QWidget *> &controls,
                 const char *role, const QMargins &pad, int gap, int descGap,
                 int controlGap )
{
    const Theme *t = Theme::instance();
    QFrame *row = new QFrame;
    row->setProperty( "role", role );
    QHBoxLayout *layout = new QHBoxLayout( row );
    layout->setContentsMargins( pad );
    layout->setSpacing( gap );

    QVBoxLayout *text = new QVBoxLayout;
    text->setSpacing( descGap );
    QFont font = t->font( Theme::Body );
    font.setWeight( QFont::Medium );
    title->setFont( font );
    /* a long translation wraps: the narrow sheet does not scroll sideways */
    title->setWordWrap( true );
    /* a form's label may be right-aligned for its old grid column */
    title->setAlignment( Qt::AlignLeading | Qt::AlignVCenter );
    /* and its size policy (Maximum, to hug that column): the text takes the
     * row's slack, so a field keeps its width at the row's end */
    title->setSizePolicy( QSizePolicy::Preferred, title->sizePolicy().verticalPolicy() );
    text->addWidget( title );
    if( !desc.isEmpty() )
    {
        QLabel *hint = new QLabel( desc );
        hint->setProperty( "role", "hint" );
        hint->setFont( t->font( Theme::Meta ) );
        hint->setWordWrap( true );
        text->addWidget( hint );
    }
    layout->addLayout( text, 1 );

    QHBoxLayout *right = new QHBoxLayout;
    right->setSpacing( controlGap );
    foreach( QWidget *control, controls )
        right->addWidget( control );
    layout->addLayout( right );
    return row;
}

void nameFromLabels( QWidget *root )
{
    foreach( QLabel *label, root->findChildren<QLabel *>() )
    {
        QWidget *buddy = label->buddy();
        if( buddy && buddy->accessibleName().isEmpty() )
            buddy->setAccessibleName( label->text().remove( QLatin1Char( '&' ) )
                                                   .remove( QLatin1Char( ':' ) ).trimmed() );
    }
    foreach( QComboBox *combo, root->findChildren<QComboBox *>() )
        if( combo->lineEdit() && combo->lineEdit()->accessibleName().isEmpty() )
            combo->lineEdit()->setAccessibleName( combo->accessibleName() );
}

/* A checkable group box disables each child while that child is still
 * being constructed (QGroupBox::childEvent); with a screen reader or
 * another UI Automation client on, the state event caches the child's
 * accessible interface as a plain QWidget's (QAccessible::updateAccessibility),
 * so its sliders, edits and buttons were no such things. Drop the
 * interfaces: Qt makes them again, now from the finished widgets. */
void dropEarlyAccessibles( QWidget *root )
{
    if( !QAccessible::isActive() )
        return;
    foreach( QWidget *w, root->findChildren<QWidget *>() )
        if( QAccessibleInterface *iface = QAccessible::queryAccessibleInterface( w ) )
            QAccessible::deleteAccessibleInterface( QAccessible::uniqueId( iface ) );
}

/* QtWidgets' own factory (qaccessiblewidgetfactory_p.h, not installed) */
QAccessibleInterface *qAccessibleFactory( const QString &classname, QObject *object );

namespace
{

/* Qt 5.6's interface for an item view, combo box or push button, with the
 * fixes screen readers need. The Windows bridge appends a control's
 * shortcut text to its name: the item views answer their name for every
 * text, the combo box answers Down and a default button Enter, so each name
 * read wrong. A list numbers its children over all the model's columns
 * while QListView's focus and selection events number rows, so those events
 * named another cell, which Windows dropped. And no item view has a focus
 * child, so Windows took the view, not its current row, as focused. And Qt
 * rebuilds its whole cell cache for every inserted row: once a client had
 * walked a list, a listing arriving row by row (Icecast, 13,000) held the
 * GUI thread for over half a minute. Rows appended renumber no cell. */
class AccessibleFix : public QAccessibleObject, public QAccessibleTableInterface
{
public:
    AccessibleFix( QObject *o, QAccessibleInterface *_qt )
        : QAccessibleObject( o ), qt( _qt ) {}
    /* Qt's interface: only its table or action side has a public destructor */
    ~AccessibleFix()
    {
        if( QAccessibleTableInterface *table = qt->tableInterface() )
            delete table;
        else
            delete qt->actionInterface();
    }

    QAccessibleInterface *focusChild() const Q_DECL_OVERRIDE
    {
        const QAbstractItemView *view = itemView();
        if( !view )
            return qt->focusChild();
        if( !view->hasFocus() )
            return NULL;
        const QModelIndex current = view->currentIndex();
        QAccessibleInterface *cell = NULL;
        if( current.isValid() && !qobject_cast<const QTreeView *>( view ) )
            cell = qt->tableInterface()->cellAt( current.row(), current.column() );
        else if( current.isValid() )
        {
            /* a tree numbers its cells by shown row, which only it knows:
             * ask for the cell where the current one is drawn */
            const QRect r = view->visualRect( current ) & view->viewport()->rect();
            if( !r.isEmpty() )
            {
                const QPoint at = view->viewport()->mapToGlobal( r.center() );
                cell = qt->childAt( at.x(), at.y() );
            }
        }
        return cell ? cell : const_cast<AccessibleFix *>( this );
    }
    QString text( QAccessible::Text t ) const Q_DECL_OVERRIDE
    {
        if( itemView() )
            return t == QAccessible::Name || t == QAccessible::Description ? qt->text( t ) : QString();
        if( t != QAccessible::Accelerator )
            return qt->text( t );
        /* a button's own mnemonic, not the Enter of the default button */
        const QPushButton *button = qobject_cast<const QPushButton *>( object() );
        return button ? QKeySequence::mnemonic( button->text() ).toString( QKeySequence::NativeText )
                      : QString();
    }
    void setText( QAccessible::Text t, const QString &text ) Q_DECL_OVERRIDE { qt->setText( t, text ); }
    QWindow *window() const Q_DECL_OVERRIDE { return qt->window(); }
    QVector<QPair<QAccessibleInterface *, QAccessible::Relation> >
        relations( QAccessible::Relation match ) const Q_DECL_OVERRIDE { return qt->relations( match ); }
    QAccessibleInterface *childAt( int x, int y ) const Q_DECL_OVERRIDE { return qt->childAt( x, y ); }
    QAccessibleInterface *parent() const Q_DECL_OVERRIDE { return qt->parent(); }
    /* a list: one child per row, the shown column's cell */
    QAccessibleInterface *child( int i ) const Q_DECL_OVERRIDE
    {
        const QListView *list = listView();
        if( !list )
            return qt->child( i );
        if( i < 0 || i >= childCount() )
            return NULL;
        return qt->tableInterface()->cellAt( i, list->modelColumn() );
    }
    int childCount() const Q_DECL_OVERRIDE
    {
        const QListView *list = listView();
        if( !list )
            return qt->childCount();
        return list->model() ? list->model()->rowCount( list->rootIndex() ) : 0;
    }
    int indexOfChild( const QAccessibleInterface *c ) const Q_DECL_OVERRIDE
    {
        if( !listView() )
            return qt->indexOfChild( c );
        QAccessibleInterface *child = const_cast<QAccessibleInterface *>( c );
        return child && child->tableCellInterface() ? child->tableCellInterface()->rowIndex() : -1;
    }
    QRect rect() const Q_DECL_OVERRIDE { return qt->rect(); }
    QAccessible::Role role() const Q_DECL_OVERRIDE { return qt->role(); }
    QAccessible::State state() const Q_DECL_OVERRIDE { return qt->state(); }
    /* Qt's action side, and its table side through this one */
    void *interface_cast( QAccessible::InterfaceType t ) Q_DECL_OVERRIDE
    {
        if( t == QAccessible::TableInterface && qt->tableInterface() )
            return static_cast<QAccessibleTableInterface *>( this );
        return qt->interface_cast( t );
    }

    /* the table side: Qt's */
    QAccessibleInterface *caption() const Q_DECL_OVERRIDE { return table()->caption(); }
    QAccessibleInterface *summary() const Q_DECL_OVERRIDE { return table()->summary(); }
    QAccessibleInterface *cellAt( int r, int c ) const Q_DECL_OVERRIDE { return table()->cellAt( r, c ); }
    int selectedCellCount() const Q_DECL_OVERRIDE { return table()->selectedCellCount(); }
    QList<QAccessibleInterface *> selectedCells() const Q_DECL_OVERRIDE { return table()->selectedCells(); }
    QString columnDescription( int c ) const Q_DECL_OVERRIDE { return table()->columnDescription( c ); }
    QString rowDescription( int r ) const Q_DECL_OVERRIDE { return table()->rowDescription( r ); }
    int selectedColumnCount() const Q_DECL_OVERRIDE { return table()->selectedColumnCount(); }
    int selectedRowCount() const Q_DECL_OVERRIDE { return table()->selectedRowCount(); }
    int columnCount() const Q_DECL_OVERRIDE { return table()->columnCount(); }
    int rowCount() const Q_DECL_OVERRIDE { return table()->rowCount(); }
    QList<int> selectedColumns() const Q_DECL_OVERRIDE { return table()->selectedColumns(); }
    QList<int> selectedRows() const Q_DECL_OVERRIDE { return table()->selectedRows(); }
    bool isColumnSelected( int c ) const Q_DECL_OVERRIDE { return table()->isColumnSelected( c ); }
    bool isRowSelected( int r ) const Q_DECL_OVERRIDE { return table()->isRowSelected( r ); }
    bool selectRow( int r ) Q_DECL_OVERRIDE { return table()->selectRow( r ); }
    bool selectColumn( int c ) Q_DECL_OVERRIDE { return table()->selectColumn( c ); }
    bool unselectRow( int r ) Q_DECL_OVERRIDE { return table()->unselectRow( r ); }
    bool unselectColumn( int c ) Q_DECL_OVERRIDE { return table()->unselectColumn( c ); }
    void modelChange( QAccessibleTableModelChangeEvent *e ) Q_DECL_OVERRIDE
    {
        /* a list's cells are its shown rows: rows appended after them
         * leave every cached cell's number as it is */
        const QListView *list = listView();
        if( list && list->model() && e->modelChangeType() == QAccessibleTableModelChangeEvent::RowsInserted
         && e->lastRow() >= list->model()->rowCount( list->rootIndex() ) - 1 )
            return;
        table()->modelChange( e );
    }

private:
    QAccessibleTableInterface *table() const { return qt->tableInterface(); }
    QAbstractItemView *itemView() const { return qobject_cast<QAbstractItemView *>( object() ); }
    QListView *listView() const { return qobject_cast<QListView *>( object() ); }
    QAccessibleInterface *qt;
};

QAccessibleInterface *accessibleFixFactory( const QString &className, QObject *o )
{
    if( className != QLatin1String( "QListView" ) && className != QLatin1String( "QTreeView" )
     && className != QLatin1String( "QTableView" ) && className != QLatin1String( "QComboBox" )
     && className != QLatin1String( "QPushButton" ) )
        return NULL;
    /* Qt's built-in widget factory (static Qt): the interface to wrap */
    QAccessibleInterface *qt = qAccessibleFactory( className, o );
    if( !qt || !( qt->tableInterface() || qt->actionInterface() ) )
        return qt;
    return new AccessibleFix( o, qt );
}

}

void installAccessibleFixes()
{
    QAccessible::installFactory( accessibleFixFactory );
}
