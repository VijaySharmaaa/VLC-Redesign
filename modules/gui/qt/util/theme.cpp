/*****************************************************************************
 * theme.cpp : colours, fonts, sizes and motion of the interface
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

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "util/theme.hpp"
#include "util/customwidgets.hpp"   /* setStyleProperty */
#include "util/imagehelper.hpp"
#include "util/redesign_icons.hpp"

#include <cassert>

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QScrollBar>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFocusEvent>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QIconEngine>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProxyStyle>
#include <QRadioButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScreen>
#include <QSettings>
#include <QSpacerItem>
#include <QStringList>
#include <QTimer>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOptionMenuItem>
#include <QTextEdit>
#include <QtMath>
#include <QVariantAnimation>
#include <QWidget>

#ifdef _WIN32
# include "util/registry.hpp"
# include "util/win_theme.hpp"
# ifndef SPI_GETCLIENTAREAANIMATION
#  define SPI_GETCLIENTAREAANIMATION 0x1042   /* Vista+, missing from XP headers */
# endif
#endif

using namespace RedesignTokens;

Theme *Theme::s_instance = NULL;

namespace
{
    /* Same order as Theme::ColorRole */
    QRgb Palette::* const paletteFields[] = {
        &Palette::chrome, &Palette::bg, &Palette::panel,
        &Palette::surface, &Palette::raised, &Palette::hover, &Palette::hover2,
        &Palette::tx, &Palette::tx2, &Palette::mute, &Palette::dim, &Palette::accTx,
        &Palette::glass, &Palette::fxbg, &Palette::stripe1, &Palette::stripe2,
        &Palette::fill, &Palette::onFill, &Palette::boost, &Palette::danger, &Palette::line,
    };
    const QRgb fixedColors[] = {
        Accent, AccentHover, OnAccent, AccentTint12, AccentTint14, AccentBorder50,
        AccentFocusRing, AccentKnobHalo, SeekKnobFill,
        Error, ErrorTint, WindowCloseHover, WindowCloseGlyph,
        VideoSurface, PausedBadgeBg, OnVideo,
    };
    const int paletteCount = sizeof(paletteFields) / sizeof(paletteFields[0]);
    static_assert(paletteCount + sizeof(fixedColors) / sizeof(fixedColors[0])
                  == Theme::ColorRoleCount, "ColorRole and the colour tables differ");
    static_assert(paletteCount == Theme::Accent, "ColorRole and the palette table differ");

    /* Same order as Theme::SizeRole */
    const int sizes[] = {
        Size::TitleBar, Size::CaptionButtonW, Size::MenuTitleH, Size::MenuItemH, Size::MenuMinW,
        Size::SidebarItemH, Size::SidebarOpenBtnH, Size::IconButton, Size::IconGlyph,
        Size::PlayDeck, Size::PausedBadge, Size::NowPlayingBarH,
        Size::SeekTrack, Size::SeekTrackHover, Size::SeekKnob, Size::SeekKnobHover, Size::VolumeW,
        Size::PlaylistRowH, Size::PlaylistL, Size::PlaylistM, Size::PlaylistS,
        Size::InputH, Size::UrlInputH, Size::SelectH,
        Size::ToggleW, Size::ToggleH, Size::ChipH,
        Size::RadiusXs, Size::RadiusSm, Size::RadiusMd, Size::RadiusLg, Size::RadiusXl, Size::RadiusTile,
    };
    static_assert(sizeof(sizes) / sizeof(sizes[0]) == Theme::SizeRoleCount,
                  "SizeRole and the size table differ");

    /* Same order as Theme::MotionRole */
    const int durations[] = {
        Motion::Popover, Motion::PanelSlide, Motion::ViewChange, Motion::Toast,
        Motion::PausedBadge, Motion::MiniPlayer, Motion::DropTarget,
        Motion::Toggle, Motion::PlayPress, Motion::ImmersiveFade,
        VideoOverlay::RingTurn, NowPlaying::SpectrumMotion, Motion::SeekLoading,
    };
    static_assert(sizeof(durations) / sizeof(durations[0]) == Theme::MotionRoleCount,
                  "MotionRole and the duration table differ");

    QString firstInstalled(const char *families)
    {
        const QStringList installed = QFontDatabase().families();
        const QStringList wanted = QString::fromLatin1(families).split(',');
        foreach (const QString &f, wanted)
            if (installed.contains(f, Qt::CaseInsensitive))
                return f;
        return wanted.last();
    }

    QString css(const QColor &c)
    {
        return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green())
                                           .arg(c.blue()).arg(c.alpha());
    }

    bool systemHighContrast()
    {
#ifdef _WIN32
        HIGHCONTRASTW hc;
        ZeroMemory(&hc, sizeof(hc));
        hc.cbSize = sizeof(hc);
        return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)
            && (hc.dwFlags & HCF_HIGHCONTRASTON);
#else
        return false;
#endif
    }

    /* A redesign icon recoloured with tint; the cone keeps its colours. */
    QPixmap tintedIcon(const QString &name, const QColor &tint, const QSize &size)
    {
        QPixmap pixmap = ImageHelper::loadSvgToPixmap(
            QString(":/redesign/%1.svg").arg(name), size.width(), size.height());
        if (name != QLatin1String(RedesignIcons::IconCone))
        {
            QPainter painter(&pixmap);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(QRect(QPoint(0, 0), pixmap.size()), tint);
        }
        return pixmap;
    }

    /* Stylesheet `image:` needs a file: write the tinted icon, at the glyph's
     * size in device pixels of the sharpest screen, to the temporary
     * directory. The colour and size are in the name, so a theme or scale
     * change gets a new url, not a stale cached image; the version too, so
     * another version's file is not reused. */
    const char tintedIconPrefix[] = "vlc-qt-";
    QString tintedIconFile(intf_thread_t *p_intf, const char *name,
                           const QColor &tint, int rotation, int glyphPx)
    {
        const int px = qCeil(glyphPx * qApp->devicePixelRatio());
        const QString path = QDir::temp().filePath(
            QString("%1%2-%3-%4-%5-%6.png").arg(QLatin1String(tintedIconPrefix))
                .arg(QLatin1String(PACKAGE_VERSION)).arg(QLatin1String(name))
                .arg(rotation).arg(tint.rgba(), 8, 16, QLatin1Char('0')).arg(px));
        if (QFile::exists(path))
            return path;
        /* logical size: tintedIcon renders it at the same device ratio */
        QImage image = tintedIcon(QLatin1String(name), tint, QSize(glyphPx, glyphPx)).toImage();
        if (rotation)
            image = image.transformed(QTransform().rotate(rotation));
        QSaveFile file(path);  /* atomic: another VLC may read it meanwhile */
        if (file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.commit())
            return path;
        msg_Warn(p_intf, "theme: cannot write %s", qtu(path));
        return QString(":/redesign/%1.svg").arg(QLatin1String(name));
    }

    const char altSeenProperty[] = "vlcAltSeen";
    const char destructiveProperty[] = "vlcDestructive"; /* Theme::setDestructive */
    /* the knob's place while it slides (0 off, 1 on); unset at rest */
    const char toggleKnobProperty[] = "vlcToggleKnob";
    const char toggleHookedProperty[] = "vlcToggleHooked";
    const char editNudgeProperty[] = "vlcTextNudge";  /* the nudge in a line edit's margins */
    /* true while the widget has focus from the keyboard: the stylesheet's
     * focus rings are [keyFocus="true"]:focus (Theme::showsFocus) */
    const char keyFocusProperty[] = "keyFocus";
    /* a window shown since its last focus change: its first focus follows
     * the input that opened it, not how that widget had it last time */
    const char windowShownProperty[] = "vlcWindowShown";

    /* a field the user types in shows its ring however it got focus, as
     * CSS :focus-visible does */
    bool isTextEntry(const QWidget *w)
    {
        if (const QLineEdit *edit = qobject_cast<const QLineEdit *>(w))
            return !edit->isReadOnly();
        if (const QTextEdit *edit = qobject_cast<const QTextEdit *>(w))
            return !edit->isReadOnly();
        if (const QPlainTextEdit *edit = qobject_cast<const QPlainTextEdit *>(w))
            return !edit->isReadOnly();
        if (const QComboBox *combo = qobject_cast<const QComboBox *>(w))
            return combo->isEditable();
        return qobject_cast<const QAbstractSpinBox *>(w) != NULL;
    }

    /* DESIGN_SPEC 3: a QCheckBox with role="toggle" is drawn as a switch;
     * it stays a check box for the keyboard and accessibility */
    bool isToggle(const QWidget *w)
    {
        return qobject_cast<const QCheckBox *>(w)
            && w->property("role").toString() == QLatin1String("toggle");
    }

    /* Scrolling a page must not change the value under the pointer: a combo
     * box, spin box or a page's slider takes the wheel only once it has the
     * focus (a click or Tab); until then the wheel scrolls the page. */
    class WheelGuard : public QObject
    {
    public:
        explicit WheelGuard(QObject *parent) : QObject(parent) {}
        bool eventFilter(QObject *o, QEvent *e) Q_DECL_OVERRIDE
        {
            if (e->type() == QEvent::Wheel && !static_cast<QWidget *>(o)->hasFocus())
            {
                e->ignore();    /* QApplication hands an ignored wheel to the parent: the page scrolls */
                return true;
            }
            return false;
        }
    };
    const char wheelGuardProperty[] = "redesignWheelGuard";

    /* What the stylesheet cannot do (DESIGN_SPEC 7, 11): menu items whose
     * check is the accent `check` icon and whose shortcut column is dimmed,
     * and check boxes and radio buttons with an outline that stays visible
     * in dark mode. The stylesheet hands these to its base style, this one,
     * because it styles neither QMenu::item nor ::indicator. */
    class ThemeStyle : public QProxyStyle
    {
    public:
        explicit ThemeStyle(QStyle *base) : QProxyStyle(base) {}

        QSize sizeFromContents(ContentsType type, const QStyleOption *opt,
                               const QSize &size, const QWidget *w) const Q_DECL_OVERRIDE
        {
            const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
            /* Combo box pop-ups ask for CT_MenuItem too, but pass the whole
             * view's size, not the label's: leave those to the base style. */
            if (type != CT_MenuItem || !mi || mi->menuItemType == QStyleOptionMenuItem::Separator
             || !qobject_cast<const QMenu *>(w) || !Theme::instance())
                return QProxyStyle::sizeFromContents(type, opt, size, w);
            const Theme *t = Theme::instance();
            /* QMenu adds the shortcut column width (tabWidth) itself */
            int width = labelX(t) + size.width() + t->px(Size::MenuTitlePadX);
            if (mi->text.contains(QLatin1Char('\t')))
                width += 2 * t->px(Size::MenuTitlePadX);
            if (mi->menuItemType == QStyleOptionMenuItem::SubMenu)
                width += t->px(Size::IconGlyph);
            return QSize(width, qMax(size.height(), t->metric(Theme::MenuItemH)));
        }

        void drawControl(ControlElement element, const QStyleOption *opt,
                         QPainter *p, const QWidget *w) const Q_DECL_OVERRIDE
        {
            const QStyleOptionMenuItem *mi = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
            Theme *t = Theme::instance();
            if (element != CE_MenuItem || !mi || !t
             || mi->menuItemType == QStyleOptionMenuItem::Separator)
            {
                QProxyStyle::drawControl(element, opt, p, w);
                return;
            }
            const bool enabled = mi->state & State_Enabled;
            const QRect r = mi->rect;
            const Qt::LayoutDirection dir = mi->direction;
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            if ((mi->state & State_Selected) && enabled)
            {
                p->setPen(Qt::NoPen);
                p->setBrush(t->ink(InkAlpha::HoverFill));
                p->drawRoundedRect(r, t->metric(Theme::RadiusSm), t->metric(Theme::RadiusSm));
            }

            /* icon column: checked items show the accent check instead */
            const int padX = t->px(Size::MenuTitlePadX);
            const int iconPx = proxy()->pixelMetric(PM_SmallIconSize, opt, w);
            const QSize iconSize(iconPx, iconPx);
            QPixmap pix;
            if (mi->checkType != QStyleOptionMenuItem::NotCheckable && mi->checked)
                pix = t->icon(RedesignIcons::IconCheck, enabled ? Theme::AccentFocusRing : Theme::Dim,
                              iconSize).pixmap(iconSize);
            else if (!mi->icon.isNull())
                pix = mi->icon.pixmap(iconSize, !enabled ? QIcon::Disabled
                                      : (mi->state & State_Selected) ? QIcon::Active : QIcon::Normal);
            if (!pix.isNull())
                drawItemPixmap(p, visualRect(dir, r, QRect(r.x() + padX, r.y(),
                                                           t->px(Size::MenuIconCol), r.height())),
                               Qt::AlignCenter, pix);

            const int arrowW = mi->menuItemType == QStyleOptionMenuItem::SubMenu ? t->px(Size::IconGlyph) : 0;
            const QRect textRect = visualRect(dir, r, QRect(r.x() + labelX(t), r.y(),
                r.width() - labelX(t) - padX - arrowW, r.height()));
            int flags = Qt::AlignTop | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine;
            if (!proxy()->styleHint(SH_UnderlineShortcut, mi, w))
                flags |= Qt::TextHideMnemonic;
            /* the label centred by its capitals; the smaller shortcut on its
             * baseline, not centred on its own (a pixel higher) */
            p->setFont(mi->font);
            const QFontMetricsF labelFm(p->font());
            const qreal baseline = textRect.top() + (textRect.height() - labelFm.height()) / 2
                                 + labelFm.ascent() - t->textNudge(p->font());
            QString label = mi->text;
            const int tab = label.indexOf(QLatin1Char('\t'));
            if (tab >= 0)
            {
                p->setPen(t->color(Theme::Mute));
                p->setFont(t->font(Theme::Meta));
                const QFontMetricsF keyFm(p->font());
                p->drawText(QRectF(textRect.left(), baseline - keyFm.ascent(), textRect.width(), keyFm.height()),
                            flags | visualAlignment(dir, Qt::AlignRight), label.mid(tab + 1));
                label.truncate(tab);
            }
            const QMenu *menu = qobject_cast<const QMenu *>(w);
            const QAction *action = menu ? menu->actionAt(r.center()) : NULL;
            p->setPen(t->color(!enabled ? Theme::Dim
                               : action && action->property(destructiveProperty).toBool()
                               ? Theme::DestructiveText : Theme::Text));
            p->setFont(mi->font);
            p->drawText(QRectF(textRect.left(), baseline - labelFm.ascent(), textRect.width(), labelFm.height()),
                        flags | visualAlignment(dir, Qt::AlignLeft), label);

            if (arrowW)
            {
                QPixmap arrow = t->icon(RedesignIcons::IconSubmenu, enabled ? Theme::Text2 : Theme::Dim,
                                        iconSize).pixmap(iconSize);
                if (dir == Qt::RightToLeft)
                    arrow = QPixmap::fromImage(arrow.toImage().mirrored(true, false));
                drawItemPixmap(p, visualRect(dir, r, QRect(r.right() + 1 - padX - arrowW,
                                                           r.y(), arrowW, r.height())),
                               Qt::AlignCenter, arrow);
            }
            p->restore();
        }

        /* Labels, buttons, check boxes, tabs, group titles and combo boxes:
         * the stylesheet style hands their text to its base style, this one */
        void drawItemText(QPainter *p, const QRect &rect, int flags, const QPalette &pal,
                          bool enabled, const QString &text,
                          QPalette::ColorRole textRole) const Q_DECL_OVERRIDE
        {
            const Theme *t = Theme::instance();
            QRect at = rect;
            if (t && (flags & Qt::AlignVCenter))
                at.translate(0, -t->textNudge(p->font()));
            /* the accent buttons' labels (Save, Play): grayscale, no ClearType fringes */
            const QColor ink = textRole == QPalette::NoRole ? p->pen().color() : pal.color(textRole);
            if (t && enabled && ink == t->color(Theme::OnAccent))
            {
                Theme::drawGrayText(p, at, flags, text, ink);
                return;
            }
            QProxyStyle::drawItemText(p, at, flags, pal, enabled, text, textRole);
        }

        /* item view rows (lists, trees, tables, combo pop-ups) */
        QRect subElementRect(SubElement se, const QStyleOption *opt,
                             const QWidget *w) const Q_DECL_OVERRIDE
        {
            QRect r = QProxyStyle::subElementRect(se, opt, w);
            const QStyleOptionViewItem *item = qstyleoption_cast<const QStyleOptionViewItem *>(opt);
            const Theme *t = Theme::instance();
            if (se == SE_ItemViewItemText && item && t && (item->displayAlignment & Qt::AlignVCenter))
                r.translate(0, -t->textNudge(item->font));
            return r;
        }

        void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p,
                           const QWidget *w) const Q_DECL_OVERRIDE
        {
            Theme *t = Theme::instance();
            if (pe == PE_FrameFocusRect && t && w && !Theme::showsFocus(w))
                return;  /* focus from the mouse: no ring */
            if (t && isToggle(w) && (pe == PE_FrameFocusRect || pe == PE_IndicatorCheckBox))
            {
                if (pe == PE_IndicatorCheckBox)
                    drawToggle(t, opt, p, w);
                return;  /* the switch draws its own focus ring */
            }
            if (pe == PE_FrameFocusRect && t
             && (qobject_cast<const QCheckBox *>(w) || qobject_cast<const QRadioButton *>(w)))
            {
                /* a 2 px accent ring like the other controls, not Fusion's faint box */
                p->save();
                p->setRenderHint(QPainter::Antialiasing);
                Theme::paintFocusRing(p, opt->rect, t->metric(Theme::RadiusXs));
                p->restore();
                return;
            }
            if ((pe != PE_IndicatorCheckBox && pe != PE_IndicatorRadioButton) || !t)
            {
                QProxyStyle::drawPrimitive(pe, opt, p, w);
                return;
            }
            const bool on = opt->state & (State_On | State_NoChange);
            const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            if (!(opt->state & State_Enabled))
                p->setOpacity(Deck::DisabledOpacityPercent / 100.);  /* DESIGN_SPEC 3: disabled controls */
            /* unchecked: the control outline, at least 3:1 against the window */
            p->setPen(t->color(on ? Theme::AccentFill : Theme::ControlLine));
            p->setBrush(t->color(on ? Theme::AccentFill : Theme::Surface));
            if (pe == PE_IndicatorRadioButton)
            {
                p->drawEllipse(r);
                if (on)
                {
                    p->setPen(Qt::NoPen);
                    p->setBrush(t->color(Theme::OnAccentFill));
                    p->drawEllipse(r.center(), r.width() / 6, r.height() / 6);
                }
            }
            else
            {
                p->drawRoundedRect(r, t->metric(Theme::RadiusXs), t->metric(Theme::RadiusXs));
                if (opt->state & State_NoChange)
                {
                    p->setPen(QPen(t->color(Theme::OnAccentFill), t->px(Size::FocusRing)));  /* scales with the box */
                    p->drawLine(QPointF(r.left() + r.width() / 4, r.center().y()),
                                QPointF(r.right() - r.width() / 4, r.center().y()));
                }
                else if (on)
                    p->drawPixmap(opt->rect, t->icon(RedesignIcons::IconCheck, Theme::OnAccentFill,
                                                     opt->rect.size()).pixmap(opt->rect.size()));
            }
            p->restore();
        }

        /* Windows shows access-key underlines only once Alt was pressed in
         * the window (or always, with the keyboard cues setting); Fusion
         * always does. Theme::eventFilter records the Alt press. */
        int styleHint(StyleHint hint, const QStyleOption *opt, const QWidget *w,
                      QStyleHintReturn *ret) const Q_DECL_OVERRIDE
        {
            if (hint != SH_UnderlineShortcut)
                return QProxyStyle::styleHint(hint, opt, w, ret);
#ifdef _WIN32
            BOOL cues = FALSE;
            if (SystemParametersInfoW(SPI_GETKEYBOARDCUES, 0, &cues, 0) && cues)
                return 1;
            /* a pop-up menu belongs to the window that opened it */
            const QWidget *window = qobject_cast<const QMenu *>(w)
                                  ? QApplication::activeWindow() : w ? w->window() : NULL;
            return window && window->property(altSeenProperty).toBool();
#else
            return QProxyStyle::styleHint(hint, opt, w, ret);
#endif
        }

        /* the switch, with room around it for its focus ring */
        int pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const Q_DECL_OVERRIDE
        {
            const Theme *t = Theme::instance();
            if (t && (m == PM_IndicatorWidth || m == PM_IndicatorHeight) && isToggle(w))
                return t->metric(m == PM_IndicatorWidth ? Theme::ToggleW : Theme::ToggleH)
                     + 4 * Size::FocusRing;
            /* the preference forms' label-to-field room (their grids set no
             * spacing); other dialogs keep the style's own */
            if (t && m == PM_LayoutHorizontalSpacing && w && w->window()->inherits("PrefsDialog"))
                return qMax(QProxyStyle::pixelMetric(m, opt, w), t->px(Size::LabelFieldGap));
            return QProxyStyle::pixelMetric(m, opt, w);
        }

        using QProxyStyle::polish;
        /* Motion::Toggle: the knob slides; at once when animations are off */
        void polish(QWidget *w) Q_DECL_OVERRIDE
        {
            QProxyStyle::polish(w);
            /* the menu's minimum here, not in the stylesheet, which also
             * expands each item's label to it (QRenderRule::adjustSize):
             * every item was the minimum plus its icon column, paddings
             * and the shortcut column wide */
            if (qobject_cast<QMenu *>(w) && Theme::instance())
                w->setMinimumWidth(Theme::instance()->metric(Theme::MenuMinW));
            /* tooltips: one inset here. A stylesheet padding is counted twice
             * (Qt's tooltip also adds it as PM_ToolTipLabelFrameWidth): far
             * too much room round the text */
            if (w->inherits("QTipLabel") && Theme::instance())
            {
                const Theme *t = Theme::instance();
                w->setContentsMargins(t->px(Size::TooltipPadX), t->px(Size::TooltipPadY),
                                      t->px(Size::TooltipPadX), t->px(Size::TooltipPadY));
            }
            /* the player's own sliders (seek, volume) keep the wheel: only
             * sliders on a scrolling page are guarded. Never a scroll bar: a
             * scroll area scrolls by handing it the wheel */
            bool onPage = false;
            if (qobject_cast<QAbstractSlider *>(w) && !qobject_cast<QScrollBar *>(w))
                for (QWidget *a = w->parentWidget(); a && !onPage; a = a->parentWidget())
                    onPage = qobject_cast<QAbstractScrollArea *>(a) != NULL;
            if ((qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w) || onPage)
                && !w->property(wheelGuardProperty).toBool())
            {
                w->setProperty(wheelGuardProperty, true);
                /* one per QApplication: the interface can start again in the same process */
                static QPointer<WheelGuard> guard;
                if (!guard)
                    guard = new WheelGuard(qApp);
                w->installEventFilter(guard);
                /* wheel focus would hand it the focus first, and the value with it */
                if (w->focusPolicy() == Qt::WheelFocus)
                    w->setFocusPolicy(Qt::StrongFocus);
            }
            QLineEdit *edit = qobject_cast<QLineEdit *>(w);
            /* not an item view's editor: it is as tall as its row, the
             * nudge cut the descenders and put the capitals on the frame */
            if (edit && edit->parentWidget()
                && qobject_cast<QAbstractItemView *>(edit->parentWidget()->parentWidget()))
                edit = NULL;
            if (edit && Theme::instance())
            {
                /* the text up by the nudge, the field's height unchanged;
                 * a repolish (another scale) replaces the earlier nudge */
                const int n = Theme::instance()->textNudge(edit->font());
                const int was = edit->property(editNudgeProperty).toInt();
                const QMargins m = edit->textMargins();
                edit->setTextMargins(m.left(), m.top() + was - n, m.right(), m.bottom() - was + n);
                edit->setProperty(editNudgeProperty, n);
            }
            if (!isToggle(w) || w->property(toggleHookedProperty).toBool())
                return;
            w->setProperty(toggleHookedProperty, true);
            QCheckBox *box = static_cast<QCheckBox *>(w);
            QObject::connect(box, &QAbstractButton::toggled, box, [box](bool on) {
                const Theme *t = Theme::instance();
                const int ms = t ? t->duration(Theme::Toggle) : 0;
                const QVariant from = box->property(toggleKnobProperty);
                foreach (QVariantAnimation *old, box->findChildren<QVariantAnimation *>(
                             QString(), Qt::FindDirectChildrenOnly))
                    delete old;
                if (ms <= 0)
                {
                    box->setProperty(toggleKnobProperty, QVariant());
                    return;
                }
                QVariantAnimation *a = new QVariantAnimation(box);
                a->setStartValue(from.isValid() ? from.toReal() : on ? 0. : 1.);
                a->setEndValue(on ? 1. : 0.);
                a->setDuration(ms);
                a->setEasingCurve(QEasingCurve::OutCubic);
                QObject::connect(a, &QVariantAnimation::valueChanged, box, [box](const QVariant &v) {
                    box->setProperty(toggleKnobProperty, v);
                    box->update();
                });
                QObject::connect(a, &QAbstractAnimation::finished, box, [box]() {
                    box->setProperty(toggleKnobProperty, QVariant());
                    box->update();
                });
                a->start(QAbstractAnimation::DeleteWhenStopped);
            });
        }

    private:
        /* The prototype's switch: off, an outlined track and a Text2 knob;
         * on, an accent track and an OnAccent knob. */
        static void drawToggle(Theme *t, const QStyleOption *opt, QPainter *p, const QWidget *w)
        {
            const bool on = opt->state & (State_On | State_NoChange);
            const QVariant knob = w->property(toggleKnobProperty);
            const qreal at = knob.isValid() ? knob.toReal() : on ? 1. : 0.;
            /* on the widget's exact centre, as a centred label's capitals
             * are: the style's whole-pixel indicator rect rounds it up */
            QRectF box(opt->rect);
            if (w && w->rect().contains(opt->rect))
                box.moveCenter(QPointF(box.center().x(), w->height() / 2.));
            const QRectF track = box.adjusted(2 * Size::FocusRing + .5, 2 * Size::FocusRing + .5,
                                              -2 * Size::FocusRing - .5, -2 * Size::FocusRing - .5);
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            if ((opt->state & State_HasFocus) && Theme::showsFocus(w))
                Theme::paintFocusRing(p, box, (box.height() - Size::FocusRing) / 2);
            if (!(opt->state & State_Enabled))
                p->setOpacity(Deck::DisabledOpacityPercent / 100.);  /* DESIGN_SPEC 3: disabled controls */
            p->setPen(t->color(on ? Theme::AccentFill : Theme::ControlLine));
            p->setBrush(on ? t->color(Theme::AccentFill) : QColor(Qt::transparent));
            p->drawRoundedRect(track, track.height() / 2, track.height() / 2);
            const qreal d = t->px(Size::ToggleKnob);
            const qreal inset = (track.height() - d) / 2;
            const qreal x = track.left() + inset + at * (track.width() - d - 2 * inset);
            p->setPen(Qt::NoPen);
            p->setBrush(t->color(on ? Theme::OnAccentFill : Theme::Text2));
            p->drawEllipse(QRectF(x, track.top() + inset, d, d));
            p->restore();
        }

        /* the label starts after the 22 px icon column */
        static int labelX(const Theme *t)
        {
            return 2 * t->px(Size::MenuTitlePadX) + t->px(Size::MenuIconCol);
        }
    };
}

Theme::Theme(intf_thread_t *_p_intf)
    : p_intf(_p_intf), dark(false), highContrast(false), keyboardInput(false), scale(1.)
{
    assert(s_instance == NULL);
    s_instance = this;
}

Theme::~Theme()
{
    s_instance = NULL;
}

bool Theme::readDark() const
{
    switch (var_InheritInteger(p_intf, "qt-redesign-theme"))
    {
    case Dark:
        return true;
    case Light:
        return false;
    default:
        /* configurations from before the redesign keep their dark palette */
        if (var_InheritBool(p_intf, "qt-dark-palette"))
            return true;
#ifdef _WIN32
        /* AppsUseLightTheme == 0 means dark; a missing value (before 1809) means light */
        return QVLCRegistry(HKEY_CURRENT_USER).ReadRegistry(
                   "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   "AppsUseLightTheme", 1) == 0;
#else
        return false;
#endif
    }
}

void Theme::apply(QApplication &app)
{
    highContrast = systemHighContrast();
    dark = readDark();
    /* Qt 5.6 scales by whole device pixel ratios only (1 at 125 %) while
     * fonts in points follow the logical dpi: the metrics take its factor */
    const QScreen *screen = QGuiApplication::primaryScreen();
    if (screen)
        scale = screen->logicalDotsPerInchY() / 96.;
    msg_Dbg(p_intf, "theme: logical dpi %.0f, device pixel ratio %.2f, scale %.3f",
            screen ? screen->logicalDotsPerInchY() : 0., app.devicePixelRatio(), scale);
    /* the stylesheet arrows other versions wrote (tintedIconFile); this
     * version's stay, another instance may be showing them */
    const QString mine = QLatin1String(tintedIconPrefix) + QLatin1String(PACKAGE_VERSION) + QLatin1Char('-');
    QDir temp = QDir::temp();
    foreach (const QString &file, temp.entryList(QStringList(QLatin1String(tintedIconPrefix) + QLatin1String("*.png")),
                                                 QDir::Files))
        if (!file.startsWith(mine))
            temp.remove(file);
    uiFamily = firstInstalled(Type::UiFamilies);
    monoFamily = firstInstalled(Type::MonoFamilies);

    /* The user's style choice from the preferences wins over Fusion. */
    const QString style = getSettings()->value("MainWindow/QtStyle", "").toString();

    setBaseStyle(style);
    if (highContrast)
    {
        /* Keep the system style and colours; only report light or dark. */
        dark = app.palette().color(QPalette::Window).lightness() < 128;
        msg_Dbg(p_intf, "theme: high contrast, keeping the system colours");
    }
    else
    {
        app.setFont(font(Body));
        msg_Dbg(p_intf, "theme: %s, font %s", dark ? "dark" : "light", qtu(uiFamily));
    }
    app.installEventFilter(this);
}

void Theme::setBaseStyle(const QString &name)
{
    if (highContrast)
    {
        if (!name.isEmpty())
            QApplication::setStyle(name);
        return;
    }
    /* Empty, or a name the factory does not know (the translated "System's
     * default" older versions stored), means Fusion: with NULL the proxy
     * would take the platform style, which ignores the token palette. */
    QStyle *base = name.isEmpty() ? NULL : QStyleFactory::create(name);
    if (!base)
        base = QStyleFactory::create(QStringLiteral("Fusion"));
    QApplication::setStyle(new ThemeStyle(base));
    applyPalette();
    qApp->setStyleSheet(styleSheet());
}

void Theme::reload()
{
    if (highContrast)
        return;  /* shortcut: high contrast is read once at start, restart to leave or enter it */
    const bool wasDark = dark;
    dark = readDark();
    msg_Dbg(p_intf, "theme: reload, %s -> %s", wasDark ? "dark" : "light",
            dark ? "dark" : "light");
    if (dark == wasDark)
        return;
    icons.clear();
    applyPalette();
    qApp->setStyleSheet(styleSheet());
#ifdef _WIN32
    foreach (QWidget *w, QApplication::topLevelWidgets())
        if (w->testAttribute(Qt::WA_WState_Created))
            applyWindowFrame(w);
#endif
    emit changed();
}

int Theme::textNudge(const QFont &font) const
{
    /* by family and size only: the offset is about half a pixel at 13 px,
     * and a weight's own rounding put a semibold label (Play) a pixel
     * below a regular one (Cancel) */
    QFont f(font.family());
    f.setPixelSize(QFontInfo(font).pixelSize());
    const QString key = f.family() + QLatin1Char('|') + QString::number(f.pixelSize());
    QHash<QString, int>::const_iterator it = nudges.constFind(key);
    if (it != nudges.constEnd())
        return it.value();
    /* capHeight() is Qt 5.8: the tight box of a capital instead */
    const QFontMetricsF fm(f);
    const qreal capH = fm.tightBoundingRect(QStringLiteral("H")).height();
    const int n = qMax(0, qRound((fm.ascent() - fm.descent() - capH) / 2));
    nudges.insert(key, n);
    return n;
}

/* A size a widget or a layout was given, and what it became at each scale
 * since: back on the first scale it is exactly what it was. A value set
 * again in between (a page re-applying its own px()) is the new base; the
 * base itself again is the base (a restyle puts back the font a widget was
 * built with). Kept on the object, so it goes with it. */
struct ThemeRescaled { int base; qreal baseScale; int last; };
Q_DECLARE_METATYPE(ThemeRescaled)

namespace
{
    int rescaled(QObject *owner, int slot, int value, qreal from, qreal to)
    {
        if (value <= 0 || value >= QWIDGETSIZE_MAX)
            return value;
        const QByteArray name = "themeRescaled" + QByteArray::number(slot);
        ThemeRescaled r = owner->property(name.constData()).value<ThemeRescaled>();
        if (r.baseScale <= 0 || (value != r.last && value != r.base))
        {
            r.base = value;
            r.baseScale = from;
        }
        r.last = qRound(r.base * to / r.baseScale);
        owner->setProperty(name.constData(), QVariant::fromValue(r));
        return r.last;
    }

    void rescaleLayout(QLayout *l, qreal from, qreal to)
    {
        int m[4];
        l->getContentsMargins(&m[0], &m[1], &m[2], &m[3]);
        for (int i = 0; i < 4; ++i)
            m[i] = rescaled(l, i, m[i], from, to);
        l->setContentsMargins(m[0], m[1], m[2], m[3]);
        if (QGridLayout *g = qobject_cast<QGridLayout *>(l))
        {
            g->setHorizontalSpacing(rescaled(l, 4, g->horizontalSpacing(), from, to));
            g->setVerticalSpacing(rescaled(l, 5, g->verticalSpacing(), from, to));
        }
        else if (QFormLayout *f = qobject_cast<QFormLayout *>(l))
        {
            f->setHorizontalSpacing(rescaled(l, 4, f->horizontalSpacing(), from, to));
            f->setVerticalSpacing(rescaled(l, 5, f->verticalSpacing(), from, to));
        }
        else
            l->setSpacing(rescaled(l, 4, l->spacing(), from, to));
        for (int i = 0; i < l->count(); ++i)
        {
            QLayoutItem *item = l->itemAt(i);
            if (QSpacerItem *s = item->spacerItem())
            {
                /* not a QObject: kept on its layout, by its place there */
                const QSize sz = s->sizeHint();
                const QSizePolicy pol = s->sizePolicy();
                s->changeSize(rescaled(l, 6 + 2 * i, sz.width(), from, to),
                              rescaled(l, 7 + 2 * i, sz.height(), from, to),
                              pol.horizontalPolicy(), pol.verticalPolicy());
            }
            else if (item->layout())
                rescaleLayout(item->layout(), from, to);
        }
        l->invalidate();
    }

    /* a font set in pixels (Theme::font()), after the stylesheet: a
     * restyle puts back the font the widget had before it */
    void rescaleFont(QWidget *w, qreal from, qreal to)
    {
        if (w->testAttribute(Qt::WA_SetFont) && w->font().pixelSize() > 0)
        {
            QFont f = w->font();
            f.setPixelSize(rescaled(w, 4, f.pixelSize(), from, to));
            w->setFont(f);
        }
    }

    /* the sizes, margins and gaps the widget was built with. Not a
     * window's minimum and maximum: set, they would stop its layout from
     * setting them (a dialog would not grow to a bigger page); a window
     * with its own token size sets it again on Theme::changed */
    void rescaleWidget(QWidget *w, qreal from, qreal to)
    {
        if (!w->isWindow())
        {
            const QSize min = w->minimumSize(), max = w->maximumSize();
            w->setMinimumSize(rescaled(w, 0, min.width(), from, to), rescaled(w, 1, min.height(), from, to));
            w->setMaximumSize(rescaled(w, 2, max.width(), from, to), rescaled(w, 3, max.height(), from, to));
        }
        QSize icon;
        QAbstractButton *button = qobject_cast<QAbstractButton *>(w);
        QAbstractItemView *view = qobject_cast<QAbstractItemView *>(w);
        if (button)
            icon = button->iconSize();
        else if (view)
            icon = view->iconSize();
        if (icon.isValid())
        {
            icon = QSize(rescaled(w, 5, icon.width(), from, to), rescaled(w, 6, icon.height(), from, to));
            if (button)
                button->setIconSize(icon);
            else
                view->setIconSize(icon);
        }
        if (QHeaderView *h = qobject_cast<QHeaderView *>(w))
        {
            /* setDefaultSectionSize() sets every shown section to the new
             * default: the user's widths are read before it */
            QVector<int> sizes(h->count());
            for (int i = 0; i < h->count(); ++i)
                sizes[i] = h->sectionSize(i);
            h->setMinimumSectionSize(rescaled(w, 7, h->minimumSectionSize(), from, to));
            h->setDefaultSectionSize(rescaled(w, 8, h->defaultSectionSize(), from, to));
            /* a hidden section reads 0: resizing it would show it at 0 */
            for (int i = 0; i < h->count(); ++i)
                if (!h->isSectionHidden(i)
                    && (h->sectionResizeMode(i) == QHeaderView::Interactive
                        || h->sectionResizeMode(i) == QHeaderView::Fixed))
                    h->resizeSection(i, rescaled(w, 9 + i, sizes[i], from, to));
        }
        if (w->layout())
            rescaleLayout(w->layout(), from, to);
    }
}

bool Theme::setScreen(const QScreen *screen)
{
    const qreal from = scale, to = screen ? screen->logicalDotsPerInchY() / 96. : scale;
    if (!screen || qFuzzyCompare(to, scale))
        return false;
    msg_Dbg(p_intf, "theme: screen %s, scale %.3f -> %.3f", qtu(screen->name()), scale, to);
    /* P6-6: every page grows with the text; read at the old scale, as the
     * style's own metrics still are */
    foreach (QWidget *w, QApplication::allWidgets())
        rescaleWidget(w, from, to);
    scale = to;
    icons.clear();
    nudges.clear();
    if (!highContrast)
    {
        /* the fonts that follow the application's, at this scale */
        QApplication::setFont(font(Body));
        qApp->setStyleSheet(styleSheet());
    }
    foreach (QWidget *w, QApplication::allWidgets())
        rescaleFont(w, from, to);
    /* shortcut: one scale for the whole application, the main window's; a
     * dialog on another screen keeps it. Per-window scales need px() per
     * widget: upgrade when dialogs often sit apart from the main window.
     * shortcut: high contrast keeps the system's point fonts, which Qt 5.6
     * measures at the dpi they were resolved at: text can clip after a move
     * to a screen of another scale; give it pixel fonts too if that matters. */
    emit changed();
    return true;
}

const Palette &Theme::palette() const
{
    return dark ? RedesignTokens::Dark : RedesignTokens::Light;
}

QColor Theme::color(ColorRole role) const
{
    if (role == AccentFocusRing)
        return color(dark ? Accent : AccentText);
    QColor c;
    if (role < paletteCount)
        c = QColor::fromRgba(palette().*paletteFields[role]);
    else if (role < ColorRoleCount)
        c = QColor::fromRgba(fixedColors[role - paletteCount]);
    if (!highContrast || !c.isValid())
        return c;

    /* high contrast: painted widgets take the system colours, at the token's alpha */
    QPalette::ColorGroup group = QPalette::Active;
    QPalette::ColorRole sys;
    switch (role)
    {
    case Text: case Text2:
    /* no system colour means "error": the text and icon carry it */
    case Error: case ErrorTint: case DestructiveText:
        sys = QPalette::WindowText; break;
    case ControlLine:  /* a solid outline, as the system's own fields */
        return QApplication::palette().color(QPalette::WindowText);
    case Mute: case Dim:
        group = QPalette::Disabled; sys = QPalette::Text; break;
    case Surface:
        sys = QPalette::Base; break;
    case AccentText: case Accent: case AccentHover: case AccentTint12: case AccentTint14:
    case AccentBorder50: case AccentKnobHalo:
    case AccentFill: case VolumeBoost:
        sys = QPalette::Highlight; break;
    case OnAccent: case OnAccentFill: case SeekKnobFill:  /* they sit on the accent */
        sys = QPalette::HighlightedText; break;
    case WindowCloseHover: case WindowCloseGlyph:
    case VideoSurface: case PausedBadgeBg: case OnVideo:
        return c;  /* the close button and video colours keep their meaning */
    default:       /* the backgrounds: Chrome .. Hover2, Glass, FxBg, stripes */
        sys = QPalette::Window; break;
    }
    QColor s = QApplication::palette().color(group, sys);
    s.setAlpha(c.alpha());
    return s;
}

QColor Theme::ink(int alpha) const
{
    QColor c = highContrast ? QApplication::palette().color(QPalette::WindowText)
                            : QColor::fromRgb(palette().ink);
    c.setAlpha(alpha);
    return c;
}

QFont Theme::font(TypeRole role) const
{
    static const int px[] = { Type::Display, Type::PageTitle, Type::PanelTitle,
                              Type::Body, Type::Meta, Type::Overline, Type::Mono,
                              Type::NavTitle };
    QFont f(role == Mono ? monoFamily : uiFamily);
    /* pixels at this scale: Qt 5.6 measures a point size at the primary
     * screen's dpi (QFontMetrics(font), a widget font resolved before a
     * screen change) but paints it at the window's */
    f.setPixelSize(this->px(px[role]));
    if (role == Display || role == PageTitle || role == PanelTitle || role == Overline
        || role == NavTitle)
        f.setWeight(QFont::DemiBold);
    /* drawn in capitals, the text stays as translated (screen readers) */
    if (role == Overline)
        f.setCapitalization(QFont::AllUppercase);
    return f;
}

int Theme::metric(SizeRole role) const
{
    return role >= 0 && role < SizeRoleCount ? px(sizes[role]) : 0;
}

int Theme::duration(MotionRole role) const
{
#ifdef _WIN32
    BOOL animate = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate)
        return 0;
#endif
    return role >= 0 && role < MotionRoleCount ? durations[role] : 0;
}

QIcon Theme::icon(const QString &name, ColorRole role, const QSize &requested)
{
    const QSize size = requested.isEmpty()
                     ? QSize(px(Size::IconGlyph), px(Size::IconGlyph)) : requested;
    const QColor tint = color(role);
    const QString key = QString("%1|%2|%3x%4").arg(name).arg(tint.rgba())
                                              .arg(size.width()).arg(size.height());
    QHash<QString, QIcon>::const_iterator it = icons.constFind(key);
    if (it != icons.constEnd())
        return it.value();

    const QString path = QString(":/redesign/%1.svg").arg(name);
    QIcon result;
    if (!QFile::exists(path))
        msg_Warn(p_intf, "theme: missing icon %s", qtu(path));
    else
        result = QIcon(tintedIcon(name, tint, size));
    icons.insert(key, result);  /* also caches a miss, so it warns once */
    return result;
}

namespace
{
    class ThemedIconEngine : public QIconEngine
    {
    public:
        ThemedIconEngine(const char *_name, Theme::ColorRole _role, int _glyph)
            : name(QLatin1String(_name)), role(_role), glyph(_glyph) {}

        QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) Q_DECL_OVERRIDE
        {
            Theme *t = Theme::instance();
            if (!t)
                return QPixmap();
            if (glyph <= 0)
                return t->icon(name, role, size).pixmap(size, mode, state);
            /* size is in device pixels: QIcon asked for the window's ratio */
            QPixmap canvas(size);
            canvas.fill(Qt::transparent);
            QPainter p(&canvas);
            draw(&p, glyphRect(canvas.rect(), qApp->devicePixelRatio()), mode, state);
            return canvas;
        }
        void paint(QPainter *p, const QRect &rect, QIcon::Mode mode, QIcon::State state) Q_DECL_OVERRIDE
        {
            draw(p, glyphRect(rect, 1), mode, state);
        }
        QIconEngine *clone() const Q_DECL_OVERRIDE
        {
            return new ThemedIconEngine(*this);
        }

    private:
        /* the whole box, or the glyph's token size (ratio: px per px) centred in it */
        QRect glyphRect(const QRect &box, qreal ratio) const
        {
            const Theme *t = Theme::instance();
            if (glyph <= 0 || !t)
                return box;
            const int side = qMin(qRound(t->px(glyph) * ratio), qMin(box.width(), box.height()));
            QRect r(0, 0, side, side);
            r.moveCenter(box.center());
            return r;
        }
        /* rendered at r's logical size: Theme::icon adds the device ratio */
        void draw(QPainter *p, const QRect &r, QIcon::Mode mode, QIcon::State state)
        {
            Theme *t = Theme::instance();
            if (t)
                p->drawPixmap(r, t->icon(name, role, r.size()).pixmap(r.size(), mode, state));
        }

        QString name;
        Theme::ColorRole role;
        int glyph;
    };
}

QIcon Theme::themedIcon(const char *name, ColorRole role, int glyphPx)
{
    return QIcon(new ThemedIconEngine(name, role, glyphPx));
}

bool Theme::showsFocus(const QWidget *w)
{
    const QWidget *focus = QApplication::focusWidget();  /* a focus proxy's target */
    return w && focus && w->hasFocus() && focus->property(keyFocusProperty).toBool();
}

void Theme::paintFocusRing(QPainter *p, const QRectF &r, qreal radius)
{
    if (!s_instance)
        return;
    const qreal inset = Size::FocusRing / 2.;
    p->setPen(QPen(s_instance->color(AccentFocusRing), Size::FocusRing));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(r.adjusted(inset, inset, -inset, -inset), radius, radius);
}

/* Qt 5.6 has no per-font switch for ClearType (QFont::NoSubpixelAntialias
 * is 5.8) but draws grayscale glyphs into any image that is not
 * ARGB32_Premultiplied or RGB32 (QRasterPaintEngine::begin): draw the text
 * there, then onto the widget. Those grayscale glyphs come from GDI, which
 * obeys the font's gasp table: at UI sizes Segoe UI gets no smoothing, only
 * pixel-snapped stems. So the text is drawn at 4x the device's pixel ratio,
 * where it is smoothed, and averaged down; the result is cached, as lists
 * (the EPG grid, the plugins) repaint the same labels often. */
void Theme::drawGrayText(QPainter *p, const QRect &r, int flags, const QString &text, const QColor &c)
{
    static const int SuperSample = 4;
    const qreal dpr = p->device() ? p->device()->devicePixelRatioF() : 1.0;
    const QSize size = (QSizeF(r.size()) * dpr).toSize();
    if (size.isEmpty())
        return;
    const QString key = QString("grayText|%1|%2|%3x%4|%5|%6|%7|%8")
        .arg(p->font().key()).arg(c.rgba()).arg(r.width()).arg(r.height())
        .arg(dpr).arg(flags).arg(int(p->renderHints())).arg(text);
    QPixmap cached;
    if (QPixmapCache::find(key, &cached))
    {
        p->drawPixmap(r.topLeft(), cached);
        return;
    }
    QImage big(size * SuperSample, QImage::Format_RGBA8888_Premultiplied);
    big.setDevicePixelRatio(dpr * SuperSample);
    big.fill(Qt::transparent);
    QPainter ip(&big);
    ip.setFont(p->font());
    ip.setPen(c);
    ip.setRenderHints(p->renderHints() | QPainter::TextAntialiasing);
    ip.drawText(QRect(QPoint(0, 0), r.size()), flags, text);
    ip.end();
    QImage img = big.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    img.setDevicePixelRatio(dpr);
    cached = QPixmap::fromImage(img);
    cached.setDevicePixelRatio(dpr);
    QPixmapCache::insert(key, cached);
    p->drawPixmap(r.topLeft(), cached);
}

void Theme::setDestructive(QAction *action)
{
    action->setProperty(destructiveProperty, true);
}

void Theme::applyPalette()
{
    const Palette &p = palette();
    QPalette pal(QColor::fromRgb(p.raised), QColor::fromRgb(p.bg));
    pal.setColor(QPalette::WindowText, QColor::fromRgb(p.tx));
    pal.setColor(QPalette::Base, QColor::fromRgb(p.surface));
    pal.setColor(QPalette::AlternateBase, QColor::fromRgb(p.panel));
    pal.setColor(QPalette::ToolTipBase, QColor::fromRgb(p.raised));
    pal.setColor(QPalette::ToolTipText, QColor::fromRgb(p.tx));
    pal.setColor(QPalette::Text, QColor::fromRgb(p.tx));
    pal.setColor(QPalette::ButtonText, QColor::fromRgb(p.tx));
    pal.setColor(QPalette::BrightText, QColor::fromRgb(p.tx));
    pal.setColor(QPalette::Highlight, color(Accent));
    pal.setColor(QPalette::HighlightedText, color(OnAccent));
    pal.setColor(QPalette::Link, QColor::fromRgb(p.accTx));
    pal.setColor(QPalette::LinkVisited, QColor::fromRgb(p.accTx));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor::fromRgb(p.dim));
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor::fromRgb(p.dim));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor::fromRgb(p.dim));
    pal.setColor(QPalette::Disabled, QPalette::Highlight, QColor::fromRgb(p.hover2));
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor::fromRgb(p.dim));
    QApplication::setPalette(pal);
}

/* The application stylesheet, generated from tokens only. Sizes stay those
 * of the existing layouts (no fixed heights) except menus; the redesigned
 * widgets of later phases add [role="..."] rules. SeekSlider and SoundSlider
 * paint themselves: `.QSlider` matches the exact class, not subclasses. */
QString Theme::styleSheet() const
{
    static const char qss[] = R"QSS(
QMenuBar { background: @chrome@; color: @tx2@; }
QMenuBar::item { background: transparent; padding: @menuTitlePadY@px @menuTitlePadX@px; border-radius: @radiusSm@px; }
QMenuBar::item:selected { background: @hoverFill@; color: @tx@; }
QMenuBar::item:pressed { background: @openFill@; color: @tx@; }

/* no min-width: Qt 5.6 widens every item's label to it (ThemeStyle::polish) */
QMenu { background: @raised@; color: @tx@; border: @popupBorder@; padding: @menuPad@px;
    -qt-style-features: background-color; }
QMenu::separator { height: 1px; background: @border@; margin: @menuPad@px @menuSepX@px; }

QToolTip { background: @raised@; color: @tx@; border: @popupBorder@; padding: 0; }

/* outline: 0, the [keyFocus] border is the ring: no Fusion focus box around the label too */
QPushButton { background: @raised@; color: @tx@; border: 1px solid @outline@; border-radius: @radiusMd@px; padding: @menuPad@px @buttonPadX@px; outline: 0; }
QPushButton:hover { background: @hover@; }
QPushButton:pressed, QPushButton:checked { background: @accentTint@; border-color: @accentBorder@; }
QPushButton:default { background: @accent@; color: @onAccent@; border-color: @accent@; }
QPushButton:default:hover { background: @accentHover@; }
QPushButton:disabled { background: @panel@; color: @dim@; border-color: @dividerLine@; }

QToolButton { background: transparent; border: @ring@px solid transparent; border-radius: @radiusMd@px; }
QToolButton:hover { background: @hoverFill@; }
QToolButton:pressed { background: @openFill@; }
QToolButton:checked { background: @accentTint@; }
QToolButton[popupMode="1"] { padding-right: @iconGlyph@px; }
QToolButton::menu-button { background: transparent; border: none; width: @iconGlyph@px; }
QToolButton::menu-arrow { image: url("@arrowDown@"); width: @iconGlyph@px; height: @iconGlyph@px; }
QToolButton::menu-arrow:disabled { image: url("@arrowDownDim@"); }

QLineEdit, QAbstractSpinBox, QComboBox, QTextEdit, QPlainTextEdit {
    background: @surface@; color: @tx@; border: 1px solid @controlLine@; border-radius: @radiusMd@px;
    selection-background-color: @accent@; selection-color: @onAccent@; }
QLineEdit, QAbstractSpinBox { padding: 1px @menuPad@px; }
/* a combo's vertical padding becomes its pop-up's PM_MenuVMargin, which Qt 5.6
   leaves out of the pop-up height (one row short, with a scroller): use margin */
QComboBox { margin: 1px 0; padding: 0 @menuPad@px; }
QLineEdit:hover, QAbstractSpinBox:hover, QComboBox:hover { border-color: @mute@; }
QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled { background: @panel@; color: @dim@; border-color: @dividerLine@; }
QComboBox::drop-down, QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { border: none; background: transparent; width: @iconGlyph@px; }
QComboBox::down-arrow { width: @iconGlyph@px; height: @iconGlyph@px; }
QAbstractSpinBox::up-arrow, QAbstractSpinBox::down-arrow { width: @iconGlyph@px; height: @halfGlyph@px; }
QComboBox::down-arrow, QAbstractSpinBox::down-arrow { image: url("@arrowDown@"); }
QAbstractSpinBox::up-arrow { image: url("@arrowUp@"); }
QComboBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off { image: url("@arrowDownDim@"); }
QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off { image: url("@arrowUpDim@"); }
/* popup lists: a combo's, and a completer's (a window of its own, see eventFilter) */
QComboBox QAbstractItemView, QAbstractItemView[popup="true"] { background: @raised@; border: @popupBorder@; padding: 0; selection-background-color: @hoverFill@; selection-color: @tx@; outline: 0; }

QLineEdit[keyFocus="true"]:focus, QAbstractSpinBox[keyFocus="true"]:focus, QComboBox[keyFocus="true"]:focus { border: @ring@px solid @focusRing@; padding: 0px @menuPadFocus@px; }
QComboBox[keyFocus="true"]:focus { margin: 0; }
QTextEdit[keyFocus="true"]:focus, QPlainTextEdit[keyFocus="true"]:focus, QPushButton[keyFocus="true"]:focus { border: @ring@px solid @focusRing@; }
QToolButton[keyFocus="true"]:focus { border-color: @focusRing@; }
QPushButton[keyFocus="true"]:focus { padding: @menuPadFocus@px @buttonPadXFocus@px; }

QTabWidget::pane { background: @panel@; border: 1px solid @dividerLine@; border-radius: @radiusLg@px; top: -1px; }
/* a transparent ring on every tab, so focus only colours it */
QTabBar::tab { background: transparent; color: @mute@; border: @ring@px solid transparent;
    padding: @tabPadTop@px @tabPadX@px @tabPadBottom@px; }
QTabBar::tab:hover { color: @tx@; }
QTabBar::tab:selected { color: @tx@; border-bottom-color: @fill@; }
QTabBar[keyFocus="true"]::tab:focus { color: @tx@; background: @hoverFill@; border-color: @focusRing@; border-radius: @radiusSm@px; }

/* the title's box starts at the top (origin margin), the frame half a line
   lower: the title sits centred on the frame's top line, the content below it */
QGroupBox { border: 1px solid @dividerLine@; border-radius: @radiusLg@px; margin-top: @groupTitleHalf@px; padding-top: @groupPadTop@px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: @menuTitlePadX@px; padding: 0 @menuPad@px; color: @mute@; }

/* the focus ring's second px comes from the padding: the content stays put */
QAbstractItemView { background: @surface@; alternate-background-color: @panel@; border: 1px solid @cardLine@; padding: 1px;
    selection-background-color: @accentTint@; selection-color: @tx@; }
QAbstractItemView::item:hover { background: @hoverFill@; }
QAbstractItemView::item:selected { background: @accentTint@; color: @tx@; }
/* views that draw their own row rings set [role] rules with no border, later */
QAbstractItemView[keyFocus="true"]:focus { border: @ring@px solid @focusRing@; padding: 0; }
QComboBox QAbstractItemView[keyFocus="true"]:focus, QAbstractItemView[popup="true"][keyFocus="true"]:focus { border: @popupBorder@; padding: 0; }
QHeaderView::section { background: @panel@; color: @mute@; border: none; border-bottom: 1px solid @divider@; border-right: 1px solid @divider@; padding: @menuPad@px @menuTitlePadX@px; }

QScrollBar:vertical { background: transparent; width: @scrollW@px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: @scrollW@px; margin: 0; }
QScrollBar::handle { background: @toggleOff@; border-radius: @radiusXs@px; margin: @scrollPad@px; }
QScrollBar::handle:hover { background: @mute@; }
QScrollBar::handle:vertical { min-height: @iconGlyph@px; }
QScrollBar::handle:horizontal { min-width: @iconGlyph@px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSplitter::handle { background: @divider@; }
QStatusBar { background: @chrome@; color: @mute@; border-top: 1px solid @divider@; }
QStatusBar::item { border: none; }
QStatusBar TimeLabel:hover { color: @tx@; background: @hoverFill@; }
QStatusBar .ClickableQLabel { padding: 0 @statusPadX@px; }

QLabel[role="hint"] { color: @mute@; }
/* read-only text without a box (the error dialog's details); the ring's
   width stays reserved so the text does not move when it shows */
QTextEdit[role="hint"] { background: transparent; color: @mute@; border: @ring@px solid transparent; }

.QSlider::groove:horizontal { height: @track@px; background: @trackInk@; border-radius: @trackRadius@px; }
.QSlider::groove:vertical { width: @track@px; background: @trackInk@; border-radius: @trackRadius@px; }
.QSlider::sub-page:horizontal, .QSlider::add-page:vertical { background: @fill@; border-radius: @trackRadius@px; }
.QSlider::handle:horizontal { width: @knob@px; margin: -@knobMarginA@px 0 -@knobMarginB@px; border-radius: @knobRadius@px; background: @fill@; }
.QSlider::handle:vertical { height: @knob@px; margin: 0 -@knobMarginB@px 0 -@knobMarginA@px; border-radius: @knobRadius@px; background: @fill@; }
.QSlider::handle:hover { background: @fillHover@; }
.QSlider::sub-page:horizontal:disabled, .QSlider::add-page:vertical:disabled { background: @toggleOff@; }
/* opaque: the track must not show through the knob */
.QSlider::handle:disabled { background: @toggleOffSolid@; }
.QSlider { border: @ring@px solid transparent; border-radius: @radiusSm@px; }
.QSlider[keyFocus="true"]:focus { border-color: @focusRing@; }

/* ---- Title bar (components/title_bar.cpp) ---- */
QToolButton[role="caption"] { border-radius: 0; }
QToolButton[role="caption"][nchover="true"] { background: @hoverFill@; }
QToolButton#captionClose:hover, QToolButton#captionClose:pressed { background: @closeHover@; }

/* Phase 3: playlist panel (components/playlist/playlist_panel.cpp) */
#playlistPanel QListView { background: transparent; border: none; outline: 0; }
/* Phase 3: now playing, mini player, audio mode (components/now_playing.cpp) */
QLabel[np="mute"] { color: @mute@; }
QLabel[np="accent"] { color: @accTx@; }  /* the accent is 2.4:1 on light surfaces */
QLabel[np="chip"] { background: @accentTint@; color: @accTx@; border-radius: @radiusXs@px; padding: @chipPadY@px @chipPadX@px; }
QLabel[np="chip2"] { background: @divider@; color: @tx2@; border-radius: @radiusXs@px; padding: @chipPadY@px @chipPadX@px; }
QToolButton[np="play"] { background: @accent@; border-radius: @playNowR@px; }
QToolButton[np="play"]:hover { background: @accentHover@; }
QToolButton[np="play"][keyFocus="true"]:focus { border-color: @tx@; }  /* as role="play": @onAccent@ is lost on the dark bar */
QToolButton[np="pill"] { color: @tx2@; padding: 0 @pillPadR@px 0 @pillPadL@px; }
QToolButton[np="overlay"] { background: @scrim@; border-radius: @miniRestoreR@px; }
QToolButton[np="overlay"]:hover, QToolButton[np="overlay"]:pressed { background: @onVideoHover@; }
QToolButton[np="overlay"][keyFocus="true"]:focus { border-color: @accent@; }  /* on black in both themes */
QListView[np="tracks"], QListView[np="tracks"][keyFocus="true"]:focus { background: transparent; border: none; }
/* Phase 3: deck (components/controller.cpp, deck_popover.cpp). Roles:
   deck = icon button (on = checked, open = [open="true"]), play = accent circle,
   speed = the speed label, deckSeparator, deckTime, popover, popoverDivider, popoverLink. */
QToolButton[role="deck"], QToolButton[role="speed"] { background: transparent; border: @ring@px solid transparent; border-radius: @radiusMd@px; padding: 0; }
QToolButton[role="deck"]:hover, QToolButton[role="speed"]:hover { background: @hoverFill@; }
QToolButton[role="deck"]:pressed, QToolButton[role="speed"]:pressed { background: @openFill@; }
QToolButton[role="deck"] { color: @tx@; font-weight: @semibold@; }
QToolButton[role="deck"]:disabled { color: @dim@; }
QToolButton[role="deck"]:checked { background: transparent; color: @accTx@; }
QToolButton[role="deck"][record="true"]:checked { background: @errorTint@; }
QToolButton[role="deck"]:checked:hover { background: @hoverFill@; }
QToolButton[role="deck"][open="true"], QToolButton[role="speed"][open="true"] { background: @openFill@; }
QToolButton[role="deck"][keyFocus="true"]:focus, QToolButton[role="speed"][keyFocus="true"]:focus { border-color: @focusRing@; }
QToolButton[role="speed"] { color: @tx2@; font-weight: @semibold@; padding: 0 @speedPadX@px; }
QToolButton[role="speed"][on="true"], QToolButton[role="speed"][open="true"] { color: @accTx@; }
QToolButton[role="speed"]:disabled { color: @dim@; }
QToolButton[role="speed"]::menu-indicator { image: none; width: 0; }
QToolButton[role="play"] { background: @accent@; border: @ring@px solid transparent; border-radius: @playRadius@px; padding: 0; }
QToolButton[role="play"]:hover { background: @accentHover@; }
QToolButton[role="play"]:pressed { background: @accent@; }
QToolButton[role="play"][keyFocus="true"]:focus { border-color: @tx@; }
QFrame[role="deckSeparator"] { background: @separatorInk@; border: none; margin: 0 @deckSepMargin@px; }
QLabel[role="deckTime"] { color: @tx2@; }
QFrame[role="popover"] { background: @raised@; border: @popupBorder@; }
QFrame[role="popover"] QListView, QFrame[role="popover"] QListView[keyFocus="true"]:focus { background: transparent; border: none; padding: 0; }
QFrame[role="popover"] QLabel { color: @dim@; }
QFrame[role="popoverDivider"] { background: @divider@; border: none; }
QPushButton[role="popoverLink"] { background: transparent; color: @accTx@; border: @ring@px solid transparent; border-top: 1px solid @divider@;
    border-radius: 0; text-align: left; padding: @menuPad@px; }
QPushButton[role="popoverLink"]:hover { background: @hoverFill@; }
QPushButton[role="popoverLink"][keyFocus="true"]:focus { border: @ring@px solid @focusRing@; border-radius: @radiusMd@px; padding: @menuPad@px; }
/* Phase 4: home (components/library/home_page.cpp); the delegate draws the row focus ring */
QTreeView[role="homeRecent"], QTreeView[role="homeRecent"][keyFocus="true"]:focus { background: transparent; border: none; padding: 0; outline: 0; }
QTreeView[role="homeRecent"]::item { padding: 0 @homeCellPad@px; border-bottom: 1px solid @homeRowLine@; }
QTreeView[role="homeRecent"]::item:first { padding-left: @homeRowPad@px; }
QTreeView[role="homeRecent"]::item:last { padding-right: @homeRowPad@px; }
/* not :default, which also names the button "... Enter" to screen readers */
QPushButton[role="primary"] { background: @accent@; color: @onAccent@; border-color: @accent@; font-weight: @semibold@; }
QPushButton[role="primary"]:hover { background: @accentHover@; }
/* like role="play": @focusRing@ is the accent fill itself in the dark theme */
QPushButton[role="primary"][keyFocus="true"]:focus { border-color: @tx@; }
/* Phase 4: library (components/library/) */
QListView[role="library"], QListView[role="library"][keyFocus="true"]:focus, QScrollArea[role="library"] {
    background: transparent; border: none; padding: 0; outline: 0; }
QScrollArea[role="library"] > QWidget > QWidget { background: transparent; }
QLineEdit[role="librarySearch"][keyFocus="true"]:focus { border: @ring@px solid @focusRing@; }
QPushButton[role="outline"] { background: transparent; }
QPushButton[role="outline"]:hover { background: @hoverFill@; }
QLabel[role="libraryDim"] { color: @dim@; }
/* Phase 5: effects (dialogs/extended.cpp, components/extended_panels.cpp) */
#effectsSheet QTabWidget::pane { background: transparent; border: none; }
#effectsSheet QTabWidget#effectsTabs::pane { border-top: 1px solid @divider@; }
/* the corner (dialogs/extended.cpp) has the first tab's box: no lift */
QToolButton#effectsMore { padding-right: @iconGlyph@px; }
QToolButton#effectsMore::menu-indicator { image: url("@arrowDown@"); subcontrol-origin: padding; subcontrol-position: center right;
    width: @iconGlyph@px; height: @iconGlyph@px; }
#effectsSheet QScrollArea, #effectsSheet QScrollArea > QWidget > QWidget { background: transparent; }
QPushButton[role="chip"] { background: transparent; color: @tx2@; border: 1px solid @chipBorder@; border-radius: @chipRadius@px; padding: 0 @fxChipPadX@px; }
QPushButton[role="chip"]:hover { background: @hoverFill@; }
QPushButton[role="chip"]:checked { background: @accentTint@; color: @accTx@; border-color: @accentBorder@; }
QPushButton[role="chip"][keyFocus="true"]:focus { border: @ring@px solid @focusRing@; padding: 0 @fxChipPadXFocus@px; }
QPushButton[role="chip"]:disabled { background: transparent; color: @dim@; border-color: @dividerLine@; }
QFrame[role="fxRow"] { background: @raised@; border-radius: @fxRowRadius@px; }
QToolButton[role="stepper"] { background: @stepperFill@; }
QToolButton[role="stepper"]:hover { background: @stepperHover@; }
/* Phase 5: dialogs (dialogs/open.cpp, errors.cpp; DESIGN_SPEC 7).
   openTile = an Open media tab tile, split = the accent Play split button,
   errorIcon = the round error icon, link = a text button in the accent text colour. */
QToolButton[role="openTile"] { background: @raised@; color: @tx2@; border: 1px solid transparent; border-radius: @radiusLg@px; }
QToolButton[role="openTile"]:hover { background: @hover@; color: @tx@; }
QToolButton[role="openTile"]:checked { background: @accentTint@; color: @accTx@; border-color: @accentBorder@; }
/* 2 px, unlike the 1 px checked outline; the content stays centred */
QToolButton[role="openTile"][keyFocus="true"]:focus { border: @ring@px solid @focusRing@; }
#OpenDisk QRadioButton { background: @raised@; border: 1px solid transparent; border-radius: @radiusMd@px; padding: @menuPad@px @buttonPadX@px; spacing: 0; }
#OpenDisk QRadioButton::indicator { image: none; width: 0; height: 0; border: none; }
#OpenDisk QRadioButton:hover { background: @hover@; }
#OpenDisk QRadioButton:checked { background: @accentTint@; color: @accTx@; border-color: @accentBorder@; }
#OpenDisk QRadioButton[keyFocus="true"]:focus { border-color: @focusRing@; }
QToolButton[role="split"] { background: @accent@; color: @onAccent@; font-weight: @semibold@; padding: @menuPad@px @buttonPadX@px; }
QToolButton[role="split"][popupMode="1"] { padding-right: @splitPadR@px; }
QToolButton[role="split"]:hover { background: @accentHover@; }
QToolButton[role="split"][keyFocus="true"]:focus { border-color: @onAccent@; }
QToolButton[role="split"]::menu-arrow { image: url("@arrowDownOnAccent@"); }
/* as QPushButton:disabled: on the dialog's own panel colour the outline is
   what is left of the button */
QToolButton[role="split"]:disabled { background: @panel@; color: @dim@; border-color: @dividerLine@; }
QToolButton[role="split"]::menu-arrow:disabled { image: url("@arrowDownDim@"); }
QLabel[role="errorIcon"] { background: @errorTint@; border-radius: @errorIconR@px; }
QPushButton[role="link"] { background: transparent; color: @accTx@; border: @ring@px solid transparent; }
QPushButton[role="link"]:hover { background: @hoverFill@; }
QPushButton[role="link"][keyFocus="true"]:focus { border-color: @focusRing@; }
/* netUrl = the network URL field: no arrow (netRecent lists its items), the accent ring as in 1.6.2 */
QComboBox[role="netUrl"]::drop-down { width: 0; border: none; }
QComboBox[role="netUrl"]::down-arrow { image: none; width: 0; }
QComboBox[role="netUrl"][keyFocus="true"]:focus { border-color: @focusRing@; }
QListWidget[role="netRecent"] { background: transparent; border: none; padding: 0; outline: 0; }
QListWidget[role="netRecent"]::item { padding: @menuPad@px 0; border-radius: @radiusSm@px; }
QListWidget[role="netRecent"]::item:selected { background: @hoverFill@; color: @tx@; }
QListWidget[role="netRecent"][keyFocus="true"]:focus { border: @ring@px solid @focusRing@; border-radius: @radiusMd@px; }
/* Phase 5: preferences (components/prefs_page.cpp): the Simple Preferences
   group boxes as cards of rows */
PrefsPage QScrollArea, PrefsPage QScrollArea > QWidget > QWidget { background: transparent; }
PrefsPage QGroupBox, QFrame[role="prefsCard"] { background: @surface@; border: 1px solid @cardLine@; border-radius: @prefsCardR@px; }
QFrame[role="prefsRow"], QFrame[role="prefsRowNext"] { background: transparent; border: none; }
QFrame[role="prefsRowNext"] { border-top: 1px solid @prefsRowLine@; }
/* the select height less the combo's 1 px border and 1 px margin, each side */
PrefsPage QComboBox { min-height: @prefsSelectInner@px; }
/* a row's text and number fields the same box as its selects: the row's
   own line edits, not those inside spin boxes and editable combos */
QFrame[role="prefsRow"] > QLineEdit, QFrame[role="prefsRowNext"] > QLineEdit,
QFrame[role="prefsRow"] QAbstractSpinBox, QFrame[role="prefsRowNext"] QAbstractSpinBox {
    margin: 1px 0; padding-top: 0; padding-bottom: 0; min-height: @prefsSelectInner@px; }
/* Media information, Codec and Statistics (2.1.4 / 2.1.5): the delegate
   draws the cards on the pane; the ring only for the keys */
QTreeView[role="infoCards"] { background: transparent; border: @ring@px solid transparent; padding: 0; }
QTreeView[role="infoCards"][keyFocus="true"]:focus { border-color: @focusRing@; border-radius: @radiusSm@px; }
QTreeView[role="infoCards"]::item, QTreeView[role="infoCards"]::item:hover { background: transparent; }
)QSS";

    const Palette &p = palette();
    /* a translucent colour flattened on a background */
    const auto over = [](const QColor &c, QRgb bg) {
        const qreal a = c.alphaF();
        return QColor::fromRgbF(c.redF() * a + qRed(bg) / 255. * (1 - a),
                                c.greenF() * a + qGreen(bg) / 255. * (1 - a),
                                c.blueF() * a + qBlue(bg) / 255. * (1 - a));
    };
#ifdef _WIN32
    /* DWM rounds and outlines pop-ups from Windows 11 (applyWindowFrame):
     * a square border would be clipped at the corners there */
    const bool dwmRounds = WinTheme::isWin11();
#else
    const bool dwmRounds = false;
#endif
    const int lineH = QFontMetrics(font(Body)).height();
    const auto arrow = [this](const QColor &tint, int rotation) {
        return tintedIconFile(p_intf, RedesignIcons::IconExpandMore, tint, rotation, px(Size::IconGlyph));
    };
    /* the tab's ring takes 2 px at the top and the bottom: the padding
     * shares the rest evenly, the tab keeps its height */
    const int tabPadY = qMax(0, 2 * qMax(0, (px(Size::MenuItemH) - lineH) / 2) - Size::FocusRing);
    const struct { const char *name; QString value; } vars[] = {
        { "chrome", css(QColor::fromRgb(p.chrome)) },
        { "panel", css(QColor::fromRgb(p.panel)) },
        { "surface", css(QColor::fromRgb(p.surface)) },
        { "raised", css(QColor::fromRgb(p.raised)) },
        { "hover", css(QColor::fromRgb(p.hover)) },
        { "tx", css(QColor::fromRgb(p.tx)) },
        { "tx2", css(QColor::fromRgb(p.tx2)) },
        { "mute", css(QColor::fromRgb(p.mute)) },
        { "dim", css(QColor::fromRgb(p.dim)) },
        { "accent", css(color(Accent)) },
        { "accentHover", css(color(AccentHover)) },
        { "fill", css(color(AccentFill)) },
        { "fillHover", css(color(AccentHover)) },
        /* QSS draws a rounded border as edges and corner arcs that overlap
           (qDrawBorder): a translucent colour paints the overlaps twice and
           the corners look beaded. Border colours are opaque, flattened on
           the background they sit on. */
        { "controlLine", css(over(color(ControlLine), p.surface)) },
        { "focusRing", css(color(AccentFocusRing)) },
        { "onAccent", css(color(OnAccent)) },
        { "closeHover", css(color(WindowCloseHover)) },
        { "accentTint", css(color(AccentTint14)) },
        { "accentBorder", css(over(color(AccentBorder50), over(color(AccentTint14), p.panel).rgb())) },
        { "popupBorder", dwmRounds ? QString("none")
                                   : QString("1px solid %1").arg(css(ink(InkAlpha::Border))) },
        { "hoverFill", css(ink(InkAlpha::HoverFill)) },
        { "openFill", css(ink(InkAlpha::OpenFill)) },
        { "divider", css(ink(InkAlpha::Divider)) },
        { "dividerLine", css(over(ink(InkAlpha::Divider), p.panel)) },
        { "cardLine", css(over(ink(InkAlpha::Divider), p.surface)) },
        { "border", css(ink(InkAlpha::Border)) },
        { "outline", css(over(ink(InkAlpha::Outline), p.raised)) },
        { "trackInk", css(ink(InkAlpha::Track)) },
        { "toggleOff", css(ink(InkAlpha::ToggleOff)) },
        { "toggleOffSolid", css(over(ink(InkAlpha::ToggleOff), p.surface)) },
        { "radiusXs", QString::number(px(Size::RadiusXs)) },
        { "radiusSm", QString::number(px(Size::RadiusSm)) },
        { "radiusMd", QString::number(px(Size::RadiusMd)) },
        { "radiusLg", QString::number(px(Size::RadiusLg)) },
        { "menuPad", QString::number(px(Size::MenuPanelPadding)) },
        { "statusPadX", QString::number(px(StatusBar::LabelPadX)) },
        { "menuPadFocus", QString::number(px(Size::MenuPanelPadding) - 1) },
        { "menuSepX", QString::number(2 * px(Size::MenuPanelPadding)) },
        { "menuTitlePadX", QString::number(px(Size::MenuTitlePadX)) },
        { "menuTitlePadY", QString::number(qMax(0, (px(Size::MenuTitleH) - lineH) / 2)) },
        { "tabPadTop", QString::number(tabPadY / 2) },
        { "tabPadBottom", QString::number(tabPadY - tabPadY / 2) },
        { "tabPadX", QString::number(px(Size::ButtonPadX) - Size::FocusRing) },
        /* focus rings and the transparent borders that keep their room:
           line widths, not scaled (as the painted rings) */
        { "ring", QString::number(Size::FocusRing) },
        { "buttonPadX", QString::number(px(Size::ButtonPadX)) },
        { "buttonPadXFocus", QString::number(px(Size::ButtonPadX) - 1) },
        /* a group box's title is in the application font, Body */
        { "groupTitleHalf", QString::number(lineH / 2) },
        { "groupPadTop", QString::number(lineH - lineH / 2 - 1 + px(Size::MenuPanelPadding)) },
        { "scrollW", QString::number(px(Size::ScrollBarW)) },
        { "scrollPad", QString::number(px(Size::ScrollBarPad)) },
        { "semibold", QString::number(Type::WeightSemibold) },
        { "iconGlyph", QString::number(px(Size::IconGlyph)) },
        { "halfGlyph", QString::number(px(Size::IconGlyph) / 2) },
        { "arrowDown", arrow(QColor::fromRgb(p.tx2), 0) },
        { "arrowUp", arrow(QColor::fromRgb(p.tx2), 180) },
        { "arrowDownDim", arrow(QColor::fromRgb(p.dim), 0) },
        { "arrowUpDim", arrow(QColor::fromRgb(p.dim), 180) },
        { "track", QString::number(px(Size::SeekTrack)) },
        { "trackRadius", QString::number(px(Size::SeekTrack) / 2) },
        { "knob", QString::number(px(Size::SeekKnob)) },
        { "knobRadius", QString::number(px(Size::SeekKnob) / 2) },
        /* the knob is exactly @knob@ thick: Qt drops a radius over half the
           side (qNormalizeRadii), which squared it when knob - track is odd */
        { "knobMarginA", QString::number((px(Size::SeekKnob) - px(Size::SeekTrack)) / 2) },
        { "knobMarginB", QString::number(px(Size::SeekKnob) - px(Size::SeekTrack)
                                         - (px(Size::SeekKnob) - px(Size::SeekTrack)) / 2) },
        /* Phase 3: now playing, mini player, audio mode */
        { "accTx", css(color(AccentText)) },
        { "chipPadX", QString::number(px(NowPlaying::ChipPadX)) },
        { "chipPadY", QString::number(px(NowPlaying::ChipPadY)) },
        { "playNowR", QString::number(px(Size::PlayNowBar) / 2) },
        { "pillPadL", QString::number(px(NowPlaying::PillPadLeft)) },
        { "pillPadR", QString::number(px(NowPlaying::PillPadRight)) },
        /* the tokens, not Theme's ColorRole values of the same names (they made the scrim blue) */
        { "scrim", css(QColor::fromRgba(qRgba(qRed(RedesignTokens::VideoSurface), qGreen(RedesignTokens::VideoSurface),
                                              qBlue(RedesignTokens::VideoSurface), NowPlaying::MiniRestoreBgAlpha))) },
        { "onVideoHover", css(QColor::fromRgba(qRgba(qRed(RedesignTokens::OnVideo), qGreen(RedesignTokens::OnVideo),
                                                     qBlue(RedesignTokens::OnVideo), VideoOverlay::HeaderBackHoverAlpha))) },
        { "miniRestoreR", QString::number(px(NowPlaying::MiniRestoreChip) / 2) },
        /* Phase 3: deck */
        { "separatorInk", css(ink(InkAlpha::Separator)) },
        { "deckSepMargin", QString::number(px(Deck::SeparatorMargin)) },
        { "playRadius", QString::number(px(Size::PlayDeck) / 2) },
        { "speedPadX", QString::number(px(Deck::SpeedPadX)) },
        { "errorTint", css(color(ErrorTint)) },
        /* Phase 4: home */
        { "homeCellPad", QString::number(px(Home::ColumnGap) / 2) },
        { "homeRowPad", QString::number(px(Home::RowPadX)) },
        { "homeRowLine", css(ink(InkAlpha::RowLine)) },
        /* Phase 5: effects */
        { "chipBorder", css(over(ink(InkAlpha::ChipBorder), p.fxbg)) },
        { "chipRadius", QString::number(px(Size::ChipH) / 2) },
        { "fxChipPadX", QString::number(px(Effects::ChipPadX)) },
        { "fxChipPadXFocus", QString::number(px(Effects::ChipPadX) - 1) },
        { "fxRowRadius", QString::number(px(Effects::SyncRowRadius)) },
        { "stepperFill", css(ink(InkAlpha::StepperFill)) },
        { "stepperHover", css(ink(InkAlpha::StepperHover)) },
        /* Phase 5: dialogs */
        { "splitPadR", QString::number(px(Size::IconGlyph) + px(Size::MenuPanelPadding)) },
        { "arrowDownOnAccent", arrow(color(OnAccent), 0) },
        { "errorIconR", QString::number(px(Dialogs::ErrorIcon) / 2) },
        /* Phase 5: preferences */
        { "prefsCardR", QString::number(px(Prefs::CardRadius)) },
        { "prefsRowLine", css(ink(InkAlpha::Hairline)) },
        { "prefsSelectInner", QString::number(px(Size::SelectH) - 4) },
    };

    QString out = QString::fromLatin1(qss);
    for (size_t i = 0; i < sizeof(vars) / sizeof(vars[0]); i++)
        out.replace(QLatin1Char('@') + QLatin1String(vars[i].name) + QLatin1Char('@'),
                    vars[i].value);
    if (out.contains(QLatin1Char('@')))
        msg_Err(p_intf, "theme: unresolved stylesheet token in %s",
                qtu(out.mid(out.indexOf(QLatin1Char('@')), 32)));
    return out;
}

#ifdef _WIN32
/* Title bar colours for windows, rounded corners for menus and tooltips.
 * Applied when a window is shown: its native window exists then but is not
 * on screen yet, and windows whose flags changed get it again. */
void Theme::applyWindowFrame(QWidget *w) const
{
    /* Frameless windows (fullscreen controller, time tooltip) draw their
     * own shape: no caption to colour, no corners to round. */
    if (w->windowFlags() & Qt::FramelessWindowHint)
        return;
    const Qt::WindowType type = w->windowType();
    if (type == Qt::Popup || type == Qt::ToolTip)
    {
        WinTheme::setRoundCorners(reinterpret_cast<HWND>(w->winId()));
        return;
    }
    if (type != Qt::Window && type != Qt::Dialog && type != Qt::Tool)
        return;
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    const HRESULT hrDark = WinTheme::setDarkTitleBar(hwnd, dark);
    const HRESULT hrCaption = WinTheme::setCaptionColors(hwnd, palette().chrome, palette().tx);
    WinTheme::refreshFrame(hwnd);
    msg_Dbg(p_intf, "theme: title bar of %s dark=%d hr=0x%08lx caption hr=0x%08lx",
            w->metaObject()->className(), dark,
            (unsigned long)hrDark, (unsigned long)hrCaption);
}
#endif

#ifdef _WIN32
/* The window's access-key underlines on or off (ThemeStyle::styleHint) */
static void showAccessKeys(QWidget *window, bool on)
{
    if (window->property(altSeenProperty).toBool() == on)
        return;
    window->setProperty(altSeenProperty, on);
    foreach (QWidget *child, window->findChildren<QWidget *>())
        child->update();
}
#endif

bool Theme::eventFilter(QObject *o, QEvent *e)
{
    /* focus rings for keyboard focus only: what moved the focus last. As in
     * Windows, only the keys that move the focus count: Space on Play, a
     * plain-letter hotkey or a media key left a ring on a button no one
     * tabbed to. Enter and a Ctrl or Alt shortcut count: they open a
     * folder or a dialog whose first control then takes the focus. A key
     * a shortcut takes (Ctrl+O) comes as ShortcutOverride only. */
    if (e->type() == QEvent::KeyPress || e->type() == QEvent::ShortcutOverride)
    {
        const QKeyEvent *k = static_cast<QKeyEvent *>(e);
        switch (k->key())
        {
        case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
        case Qt::Key_Home: case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
            /* a key that moves inside the focused control (the next tab,
             * row or slider step) brings no FocusIn: it gives back the ring
             * a click there hid */
            if (e->type() == QEvent::KeyPress && o == QApplication::focusWidget()
             && !o->property(keyFocusProperty).toBool())
            {
                setStyleProperty(static_cast<QWidget *>(o), keyFocusProperty, true);
                static_cast<QWidget *>(o)->update();
            }
            /* fall through */
        case Qt::Key_Tab: case Qt::Key_Backtab:
        case Qt::Key_Return: case Qt::Key_Enter:
            keyboardInput = true; break;
        case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_Shift: case Qt::Key_Meta:
            break;  /* a modifier alone: the key it goes with decides */
        default:
        {
            const Qt::KeyboardModifiers m = k->modifiers() & (Qt::ControlModifier | Qt::AltModifier);
            /* AltGr arrives as Ctrl+Alt: typing @ { or a euro sign is no shortcut */
            const bool altGr = m == (Qt::ControlModifier | Qt::AltModifier)
                && !k->text().isEmpty() && k->text().at(0).isPrint();
            if (m && !altGr)
                keyboardInput = true;
            break;
        }
        }
    }
    else if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick)
    {
        keyboardInput = false;
        /* a click that leaves the focus where it is (another tab of the
         * focused bar, a row of the focused list) brings no FocusIn: it
         * hides the ring here, as a click that moves the focus does */
        QWidget *focus = QApplication::focusWidget();
        if (focus && o->isWidgetType() && focus->property(keyFocusProperty).toBool()
         && !isTextEntry(focus)
         && (focus == o || focus->isAncestorOf(static_cast<QWidget *>(o))))
        {
            setStyleProperty(focus, keyFocusProperty, false);
            focus->update();
        }
    }
    else if (e->type() == QEvent::FocusIn && o->isWidgetType())
    {
        QWidget *w = static_cast<QWidget *>(o);
        const QVariant was = w->property(keyFocusProperty);
        bool key, moved = true;
        switch (static_cast<QFocusEvent *>(e)->reason())
        {
        /* Qt says Tab too when a focused widget hides and hands the focus on
         * (Continue, clicked, gave its ring to Play): only a real Tab counts */
        case Qt::TabFocusReason: case Qt::BacktabFocusReason:
            key = keyboardInput; break;
        case Qt::ShortcutFocusReason:
            key = true; break;
        case Qt::MouseFocusReason:
            key = false; break;
        case Qt::OtherFocusReason:  /* arrow keys in a group, or setFocus() */
            key = keyboardInput; break;
        default:  /* back from another window, a menu or a pop-up: as it was;
                   * a window just shown: as it was opened */
            key = was.isValid() && !w->window()->property(windowShownProperty).toBool()
                ? was.toBool() : keyboardInput;
            moved = false;
            break;
        }
        /* QScrollArea scrolls to a control only when Tab moves inside it:
         * the keys bringing the focus in from outside (the rail, a tab bar,
         * Close) left it out of view, so every area around it follows.
         * Its top last: one taller than the area (a group box) shows its
         * title, where the ring is, not its middle (ensureWidgetVisible) */
        if (key && moved)
            for (QWidget *p = w->parentWidget(); p; p = p->parentWidget())
                if (QScrollArea *area = qobject_cast<QScrollArea *>(p))
                    if (area->widget() && area->widget()->isAncestorOf(w))
                    {
                        const QPoint at = w->mapTo(area->widget(), QPoint());
                        area->ensureVisible(at.x() + w->width(), at.y() + w->height());
                        area->ensureVisible(at.x(), at.y());
                    }
        w->window()->setProperty(windowShownProperty, QVariant());
        key = key || isTextEntry(w);
        if (was.toBool() != key)
        {
            setStyleProperty(w, keyFocusProperty, key);
            w->update();
        }
        else if (!was.isValid())
            w->setProperty(keyFocusProperty, key);  /* remembered, the look is the same */
    }
    if (e->type() == QEvent::Show && o->isWidgetType() && static_cast<QWidget *>(o)->isWindow())
        o->setProperty(windowShownProperty, true);
    /* a list that is a window of its own (QCompleter's popup) is styled
     * as a popup, without the focus ring of the lists in a window */
    if (e->type() == QEvent::Show && o->isWidgetType()
     && static_cast<QWidget *>(o)->isWindow() && o->inherits("QAbstractItemView")
     && !o->property("popup").toBool())
    {
        setStyleProperty(static_cast<QWidget *>(o), "popup", true);
    }
#ifdef _WIN32
    if (e->type() == QEvent::Show && o->isWidgetType() && !highContrast)
    {
        QWidget *w = static_cast<QWidget *>(o);
        if (w->isWindow())
            applyWindowFrame(w);
    }
    else if (o->isWidgetType()
          && (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease)
          && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt)
    {
        /* access keys show while Alt is down and while the menu bar is
         * driven from the keys (an Alt tap, Alt+letter); released with no
         * menu open they hide again, as in Windows (ThemeStyle) */
        QWidget *window = static_cast<QWidget *>(o)->window();
        if (e->type() == QEvent::KeyPress)
            showAccessKeys(window, true);
        else    /* the menu bar takes an Alt tap after this filter: look once it has */
            QTimer::singleShot(0, window, [window]() {
                const QMenuBar *bar = window->findChild<QMenuBar *>();
                showAccessKeys(window, bar && bar->activeAction());
            });
    }
    else if ((e->type() == QEvent::WindowDeactivate && o->isWidgetType() && static_cast<QWidget *>(o)->isWindow())
          || (e->type() == QEvent::Hide && qobject_cast<QMenu *>(o)))
    {
        /* Alt+Tab away, or the keyboard's menu closed: hidden again */
        QWidget *window = qobject_cast<QMenu *>(o) ? QApplication::activeWindow() : static_cast<QWidget *>(o);
        const QMenuBar *bar = window ? window->findChild<QMenuBar *>() : NULL;
        if (window && !(bar && bar->activeAction() && e->type() == QEvent::Hide))
            showAccessKeys(window, false);
    }
    else if (o->isWidgetType()
          && (e->type() == QEvent::KeyPress || e->type() == QEvent::MouseButtonPress)
          && !(QApplication::queryKeyboardModifiers() & Qt::AltModifier))
    {
        /* Esc or a click that leaves the menu bar's key mode (no menu was
         * opened, so no Hide above): look once the bar has handled it */
        QWidget *window = static_cast<QWidget *>(o)->window();
        if (window && window->property(altSeenProperty).toBool())
            QTimer::singleShot(0, window, [window]() {
                const QMenuBar *bar = window->findChild<QMenuBar *>();
                if (!(bar && bar->activeAction()) && !QApplication::activePopupWidget())
                    showAccessKeys(window, false);
            });
    }
#endif
    return QObject::eventFilter(o, e);
}
