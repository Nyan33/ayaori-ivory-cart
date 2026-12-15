// SPDX-License-Identifier: AGPL-3.0-only
#include "editor.hpp"
#include "choice.hpp"
#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace ivory::ui {
namespace {
constexpr const char* stylesheet = R"(
QFrame#sheet { border:1px solid #111923; border-radius:12px;
 background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #38485d,stop:1 #1c293b); }
QLabel {color:#ebf4ff; background:transparent; font-size:13px;}
QLabel#caption {font-size:11px; color:#c3d6e5;}
QLineEdit, QListView, QComboBox, QComboBox QAbstractItemView {
 color:#eff6ff; background:#142130; border:1px solid #101823; border-radius:5px;
 selection-background-color:#376282; selection-color:white; font-size:13px; }
QLineEdit,QComboBox {padding:5px 8px; min-height:20px;}
QLineEdit:focus,QComboBox:focus,QPushButton:focus,QListView:focus{border:1px solid #93dafa;}
QPushButton {color:#f5f8ff; font-weight:600; font-size:12px; border:1px solid #101827;
 border-radius:5px; padding:6px; min-height:19px;
 background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #53677d, stop:.07 #40546b,stop:1 #2a384b);}
QPushButton:hover {background:#48637d;}
QPushButton:pressed {background:#1b2939;}
QPushButton#open {color:#ffdc95;}
QPushButton#dismiss {border:0;background:transparent;font-size:17px;}
QPushButton#dismiss:hover,QPushButton#dismiss:focus {background:#4b6176;}
QScrollBar:vertical {background:#142130; width:10px; margin:0;}
QScrollBar::handle:vertical {background:#91a9bd; min-height:18px;border-radius:4px;}
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;}
QSlider::groove:horizontal {background:#0e1926;border:1px solid #617080;height:4px;border-radius:3px;}
QSlider::sub-page:horizontal {background:#80c8e5;border-radius:3px;}
QSlider::handle:horizontal {width:15px; margin:-6px 0; border-radius:7px; border:1px solid #172231;
 background:qradialgradient(cx:.36,cy:.24,radius:.9,fx:.36,fy:.24,stop:0 #f7fbff,stop:.75 #8eacbf,stop:1 #516273);}
QSlider:focus::handle:horizontal{border:1px solid #90def8;}
)";
QString format(int index, float value) {
    switch (index) {
    case volume:
        return value <= -60 ? QString("Mute") : QString::number(value, 'f', 1) + " dB";
    case balance:
        return std::abs(value) < .5f ? QString("Center")
                                     : QString::number(qRound(std::abs(value))) + (value < 0 ? " L" : " R");
    case transpose:
        return QString::number(value, 'f', 2) + " st";
    case attack:
        return QString::number(qRound(value)) + " ms";
    default:
        return QString::number(qRound(value)) + "%";
    }
}
QString indexOf(int bank, int program) {
    return QString("%1:%2").arg(bank, 3, 10, QChar('0')).arg(program, 3, 10, QChar('0'));
}
QString text(const char* buffer, size_t size) {
    return QString::fromUtf8(buffer, qsizetype(std::find(buffer, buffer + size, '\0') - buffer)).simplified();
}
} // namespace
Editor::Editor(const AyEditorHostV1& h, const AyEditorMediaV1* m)
    : host(h), scene(Model::load(h.asset, h.assetBytes)) {
    host.asset = nullptr;
    host.assetBytes = 0;
    if (m)
        media = *m;
    for (uint32_t i = 0; i < count; ++i)
        values[i] = parameters[i].initial;
    setObjectName("ivoryEditor");
    setWindowTitle("Ivory Cart");
    setAccessibleName("Ivory Cart instrument");
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_QuitOnClose, false);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 220);
    resize(960, 600);
    buildPicker();
    buildSettings();
    feedback = new QLabel(this);
    feedback->setTextFormat(Qt::PlainText);
    feedback->hide();
    feedback->setAlignment(Qt::AlignCenter);
    feedback->setStyleSheet(
        "background:#15202e;color:#ffe1a3;border:1px solid #756c5b;border-radius:6px;padding:7px;");
    connect(&poll, &QTimer::timeout, this, [this] { refresh(); });
    poll.setInterval(120);
    connect(&motion, &QTimer::timeout, this, [this] { animate(); });
    motion.setInterval(16);
    clearFeedback.setSingleShot(true);
    connect(&clearFeedback, &QTimer::timeout, feedback, &QLabel::hide);
    stopPreview.setSingleShot(true);
    connect(&stopPreview, &QTimer::timeout, this, [this] { cancelPreview(); });
    auto shortcut = [this](QKeySequence key, auto fn) {
        auto* s = new QShortcut(key, this);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        connect(s, &QShortcut::activated, this, fn);
    };
    shortcut(QKeySequence::Open, [this] {
        if (!animating)
            openBank();
    });
    shortcut(QKeySequence(Qt::Key_Escape), [this] {
        if (gesture >= 0)
            finish(false);
        else if (mode != closed)
            reveal(false);
        else
            close();
    });
    refresh();
    updateSettings();
    updateDisplay();
}
Editor::~Editor() {
    cleanUp();
}
void Editor::buildPicker() {
    picker = new QFrame(this);
    picker->setObjectName("sheet");
    picker->setStyleSheet(stylesheet);
    picker->hide();
    auto* layout = new QVBoxLayout(picker);
    layout->setSpacing(5);
    layout->setContentsMargins(10, 6, 10, 10);
    auto* header = new QHBoxLayout;
    bankName = new QLabel;
    bankName->setMinimumWidth(10);
    bankName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bankName->setTextFormat(Qt::PlainText);
    header->addWidget(bankName, 1);
    open = new QPushButton("Open SF2…");
    open->setObjectName("open");
    header->addWidget(open);
    auto* x = new QPushButton("×");
    x->setObjectName("dismiss");
    x->setAccessibleName("Close cartridge");
    header->addWidget(x);
    layout->addLayout(header);
    search = new QLineEdit;
    search->setObjectName("search");
    search->setAccessibleName("Filter programs");
    search->setClearButtonEnabled(true);
    search->setPlaceholderText("Search name or bank:program");
    layout->addWidget(search);
    auto* hint = new QLabel("    Preset");
    hint->setObjectName("caption");
    auto* rhs = new QLabel("Bank : Program             ");
    rhs->setObjectName("caption");
    auto* line = new QHBoxLayout;
    line->addWidget(hint, 1);
    line->addWidget(rhs);
    layout->addLayout(line);
    choices = new ChoiceList(picker);
    layout->addWidget(choices, 1);
    choices->selectProgram = [this](int value) { selectProgram(value); };
    choices->previewProgram = [this](int value) { previewProgram(value); };
    connect(open, &QPushButton::clicked, this, [this] { openBank(); });
    connect(x, &QPushButton::clicked, this, [this] { reveal(false); });
    connect(search, &QLineEdit::textChanged, this, [this](const QString& s) {
        choices->bank->filter(s);
        choices->position(int(values[preset]));
        if (!choices->currentIndex().isValid() && choices->bank->rowCount())
            choices->setCurrentIndex(choices->bank->index(0, 0));
    });
    connect(search, &QLineEdit::returnPressed, this, [this] {
        if (!choices->currentIndex().isValid())
            return;
        selectProgram(choices->currentIndex().data(Qt::UserRole + 2).toInt());
    });
}
void Editor::buildSettings() {
    pak = new QFrame(this);
    pak->setObjectName("sheet");
    pak->setStyleSheet(stylesheet);
    pak->hide();
    auto* layout = new QGridLayout(pak);
    layout->setContentsMargins(13, 6, 10, 9);
    layout->setHorizontalSpacing(8);
    layout->setVerticalSpacing(4);
    layout->setColumnStretch(1, 1);
    auto* title = new QLabel("Expansion Pak");
    title->setStyleSheet("font-weight:bold;font-size:15px;color:#c4eaff");
    layout->addWidget(title, 0, 0, 1, 2);
    auto* x = new QPushButton("×");
    x->setAccessibleName("Close Expansion Pak");
    x->setObjectName("dismiss");
    layout->addWidget(x, 0, 2, Qt::AlignRight);
    connect(x, &QPushButton::clicked, this, [this] { reveal(false); });
    for (int i = 0; i < 3; ++i) {
        const int id = transpose + i;
        const auto& spec = parameters[id];
        const int scale = i == 0 ? 100 : 1;
        auto* slider = sliders[i] = new QSlider(Qt::Horizontal);
        slider->setRange(qRound(spec.minimum * scale), qRound(spec.maximum * scale));
        slider->setAccessibleName(spec.name);
        slider->setObjectName(QString("control%1").arg(i));
        slider->setMinimumHeight(22);
        readouts[i] = new QLabel;
        readouts[i]->setMinimumWidth(71);
        layout->addWidget(new QLabel(spec.name), i + 1, 0);
        layout->addWidget(slider, i + 1, 1);
        layout->addWidget(readouts[i], i + 1, 2, Qt::AlignRight);
        connect(slider, &QSlider::sliderPressed, this, [this, id] { begin(id); });
        connect(slider, &QSlider::sliderReleased, this, [this] { finish(true); });
        connect(slider, &QSlider::valueChanged, this, [this, id, scale](int v) {
            if (gesture == id)
                change(float(v) / scale);
            else
                single(id, float(v) / scale);
        });
    }
    voiceLimit = new QComboBox;
    voiceLimit->setObjectName("polyphony");
    voiceLimit->setAccessibleName("Voice limit");
    voiceLimit->addItems({"8", "16", "32", "64"});
    connect(voiceLimit, &QComboBox::activated, this, [this](int value) { single(polyphony, float(value)); });
    layout->addWidget(new QLabel("Voices"), 4, 0);
    layout->addWidget(voiceLimit, 4, 1, 1, 2);
}
void Editor::updateSettings() {
    for (int i = 0; i < 3; ++i) {
        const auto value = values[transpose + i];
        const QSignalBlocker block(sliders[i]);
        sliders[i]->setValue(qRound(value * (i == 0 ? 100 : 1)));
        readouts[i]->setText(format(transpose + i, value));
    }
    voiceLimit->setCurrentIndex(int(values[polyphony]));
}
void Editor::updateDisplay() {
    const auto id = int(values[preset]);
    if (identity.status == AY_MEDIA_MISSING) {
        display = "Relink SF2";
        number.clear();
    } else if (const auto* program = choices->bank->find(id)) {
        display = program->label;
        number = program->number;
    } else if (identity.status == AY_MEDIA_READY) {
        display = "Unknown patch";
        number = indexOf(id / 128, id % 128);
    } else if (media.header) {
        display = "Open SF2…";
        number.clear();
    } else {
        display = "Bank / Program";
        number = indexOf(id / 128, id % 128);
    }
    update();
}
void Editor::refresh() {
    bool changed = false;
    for (uint32_t i = 0; i < count; ++i) {
        float v = 0;
        if (int(i) == gesture || !host.read(host.context, firstID + i, &v) ||
            !ay_value_v2(parameters + i, v) || values[i] == v)
            continue;
        values[i] = v;
        if (i < 4)
            frame = {};
        changed = true;
    }
    if (media.header) {
        AyMediaHeaderV1 next{};
        if (!media.header(media.context, &next) || !next.instance || !next.revision || next.count > 65535 ||
            next.status > AY_MEDIA_MISSING || (next.status == AY_MEDIA_READY) != (next.count > 0))
            return;
        if (next.instance != identity.instance || next.revision != identity.revision) {
            std::vector<Program> programs;
            programs.reserve(next.count);
            std::array<AyMediaRowV1, AY_EDITOR_MEDIA_PAGE_V1> page{};
            for (uint32_t offset = 0; offset < next.count;) {
                const auto n = std::min(next.count - offset, AY_EDITOR_MEDIA_PAGE_V1);
                if (!media.rows(media.context, next.instance, next.revision, offset, n, page.data()))
                    return;
                for (uint32_t i = 0; i < n; ++i) {
                    const auto& row = page[i];
                    if (row.bank > 16383 || row.program > 127)
                        return;
                    auto name = text(row.name, sizeof(row.name));
                    programs.push_back({name.isEmpty() ? QString("Program %1").arg(row.program) : name,
                                        indexOf(row.bank, row.program), int(row.bank * 128 + row.program)});
                }
                offset += n;
            }
            cancelPreview();
            identity = next;
            choices->bank->replace(std::move(programs));
            search->clear();
            QString name = text(next.label, sizeof(next.label));
            bankName->setText(name.isEmpty() ? "SoundFont 2" : name);
            bankName->setToolTip(name);
            open->setText(next.status == AY_MEDIA_MISSING ? "Relink SF2…" : "Open SF2…");
            changed = true;
        }
    }
    if (changed) {
        updateSettings();
        updateDisplay();
        choices->position(int(values[preset]));
    }
}
void Editor::message(const QString& m) {
    feedback->setText(feedback->fontMetrics().elidedText(m, Qt::ElideRight, width() - 50));
    feedback->adjustSize();
    feedback->move((width() - feedback->width()) / 2, 12);
    feedback->show();
    feedback->raise();
    clearFeedback.start(3300);
}
void Editor::selectProgram(int value) {
    if (!choices->bank->find(value))
        return;
    const auto stamp = identity;
    refresh();
    if (identity.instance != stamp.instance || identity.revision != stamp.revision) {
        message("Bank changed. Select again.");
        return;
    }
    cancelPreview();
    single(preset, float(value));
    if (int(values[preset]) == value)
        reveal(false);
}
void Editor::previewProgram(int value) {
    if (!choices->bank->find(value) || !media.audition)
        return;
    cancelPreview();
    if (media.audition(media.context, identity.instance, identity.revision, value / 128, value % 128, 60,
                       .85f)) {
        playing = value;
        stopPreview.start(750);
    } else
        message("Preview unavailable");
}
void Editor::cancelPreview() {
    stopPreview.stop();
    if (playing >= 0 && media.audition)
        media.audition(media.context, identity.instance, identity.revision, playing / 128, playing % 128, 60,
                       0);
    playing = -1;
}
void Editor::openBank() {
    if (!media.choose) {
        message("Open a bank in a media-aware host");
        return;
    }
    if (!identity.instance) {
        message("No active media session");
        return;
    }
    finish(false);
    cancelPreview();
    audition(false);
    const bool relink = identity.status == AY_MEDIA_MISSING;
    const int ok = media.choose(media.context, identity.instance, identity.revision, relink);
    if (ok < 0)
        message(relink ? "Select the original SoundFont" : "Could not open this SoundFont");
    refresh();
}
void Editor::begin(int index) {
    if (gesture >= 0 || index < 0 || index >= int(count))
        return;
    anchorValue = values[index];
    if (host.edit(host.context, AY_EDIT_BEGIN, firstID + index, anchorValue))
        gesture = index;
    else
        message("The host is busy");
}
void Editor::change(float v) {
    if (gesture < 0)
        return;
    const auto& p = parameters[gesture];
    v = std::clamp(v, p.minimum, p.maximum);
    if (values[gesture] == v)
        return;
    if (!host.edit(host.context, AY_EDIT_SET, p.id, v)) {
        finish(false);
        message("Change declined by the host");
        return;
    }
    values[gesture] = v;
    if (gesture < 4)
        frame = {};
    updateSettings();
    updateDisplay();
}
void Editor::finish(bool commit) {
    if (gesture < 0)
        return;
    const int i = gesture;
    gesture = -1;
    const float v = commit ? values[i] : anchorValue;
    if (!host.edit(host.context, commit ? AY_EDIT_END : AY_EDIT_CANCEL, firstID + i, v))
        message("Change not accepted");
    values[i] = v;
    if (i < 4)
        frame = {};
    refresh();
    updateSettings();
    updateDisplay();
}
void Editor::single(int index, float value) {
    if (gesture < 0) {
        begin(index);
        change(value);
        finish(true);
    }
}
void Editor::audition(bool pressed) {
    if (holding == pressed)
        return;
    if (pressed && media.header && identity.status != AY_MEDIA_READY) {
        message("Load a SoundFont first");
        return;
    }
    holding = pressed && host.preview(host.context, 1, 69, .85f);
    if (!pressed)
        host.preview(host.context, 1, 69, 0);
    update();
}
void Editor::cleanUp() {
    poll.stop();
    motion.stop();
    clearFeedback.stop();
    feedback->hide();
    finish(false);
    cancelPreview();
    audition(false);
    mode = closed;
    openness = 0;
    animating = false;
    setProperty("transitionActive", false);
    picker->hide();
    pak->hide();
    frame = {};
}
void Editor::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    refresh();
    poll.start();
}
void Editor::hideEvent(QHideEvent* e) {
    cleanUp();
    QWidget::hideEvent(e);
}
void Editor::toggle(Mode next) {
    if (animating)
        return;
    if (mode != closed) {
        reveal(false);
        return;
    }
    if (next == library && !media.header) {
        message("Select your SoundFont in the host");
        return;
    }
    mode = next;
    reveal(true);
}
void Editor::reveal(bool opening) {
    finish(false);
    cancelPreview();
    audition(false);
    picker->hide();
    pak->hide();
    hover = -1;
    from = openness;
    to = opening ? 1.f : 0.f;
    animating = true;
    setProperty("transitionActive", true);
    clock.restart();
    motion.start();
    animate();
}
void Editor::animate() {
    float t = std::min(1.f, float(clock.elapsed()) / 215.f);
    float e = t * t * (3 - 2 * t);
    openness = from + (to - from) * e;
    frame = {};
    if (t >= 1) {
        motion.stop();
        animating = false;
        setProperty("transitionActive", false);
        if (to < .5f) {
            mode = closed;
            setFocus(Qt::OtherFocusReason);
        } else if (mode == library) {
            picker->show();
            search->setFocus(Qt::OtherFocusReason);
            search->selectAll();
            choices->position(int(values[preset]));
        } else {
            pak->show();
            sliders[0]->setFocus(Qt::OtherFocusReason);
        }
    }
    update();
}
QRectF Editor::viewport() const {
    auto scale = std::min(width() / 960., height() / 600.);
    return {(width() - 960 * scale) * .5, (height() - 600 * scale) * .5, 960 * scale, 600 * scale};
}
QPointF Editor::canvas(QPointF p) const {
    return (p - viewport().topLeft()) * (960 / viewport().width());
}
QRectF Editor::gear() const {
    const int d = width() < 540 ? 31 : 41, x = width() < 540 ? 7 : 19;
    return {double(width() - d - x), double(x), double(d), double(d)};
}
void Editor::placePanels() {
    const int w = std::min(508, width() - 18), h = std::min(314, height() - 22);
    picker->setGeometry((width() - w) / 2, height() - h - std::min(30, height() / 20), w, h);
    const int a = std::min(370, width() - 18), b = std::min(198, height() - 16);
    pak->setGeometry((width() - a) / 2, height() - b - std::min(36, height() / 22), a, b);
}
void Editor::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    placePanels();
}
int Editor::target(QPointF p) const {
    if (gear().contains(p))
        return pakControl;
    const auto q = canvas(p);
    for (int i = 0; i < 4; ++i)
        if (QLineF(q, Scene::knob(i)).length() < std::clamp(17000. / width(), 37., 58.))
            return i;
    if (QRectF(395, 248, 184, 68).contains(q))
        return pakControl;
    if (QRectF(292, 91, 328, 182).contains(q))
        return cardControl;
    if (QRectF(368, 312, 276, 51).contains(q))
        return listenControl;
    return -1;
}
void Editor::trigger(int i) {
    if (i == cardControl)
        toggle(library);
    if (i == pakControl)
        toggle(settings);
    if (i == listenControl)
        audition(true);
}
void Editor::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || animating)
        return;
    if (mode != closed) {
        reveal(false);
        return;
    }
    focus = -1;
    hover = target(e->position());
    if (hover >= 0 && hover < 4) {
        anchorY = e->position().y();
        begin(hover);
    } else
        trigger(hover);
    update();
}
void Editor::mouseDoubleClickEvent(QMouseEvent* e) {
    const int i = target(e->position());
    if (mode == closed && e->button() == Qt::LeftButton && i >= 0 && i < 4) {
        finish(false);
        single(i, parameters[i].initial);
    }
}
void Editor::mouseMoveEvent(QMouseEvent* e) {
    if (mode != closed)
        return;
    if (gesture >= 0 && gesture < 4) {
        const auto& p = parameters[gesture];
        const float units = (p.maximum - p.minimum) / (e->modifiers() & Qt::ShiftModifier ? 1450 : 156);
        change(anchorValue + float(anchorY - e->position().y()) * units);
        return;
    }
    hover = target(e->position());
    setCursor(hover < 0 ? Qt::ArrowCursor : hover < 4 ? Qt::SizeVerCursor : Qt::PointingHandCursor);
    update();
}
void Editor::leaveEvent(QEvent* e) {
    hover = -1;
    unsetCursor();
    update();
    QWidget::leaveEvent(e);
}
void Editor::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        if (gesture >= 0 && gesture < 4)
            finish(true);
        audition(false);
    }
}
void Editor::wheelEvent(QWheelEvent* e) {
    int i = target(e->position());
    if (mode != closed || i < 0 || i > 3 || !e->angleDelta().y()) {
        e->ignore();
        return;
    }
    single(i,
           values[i] + (e->angleDelta().y() > 0 ? 1 : -1) * (e->modifiers() & Qt::ShiftModifier ? .1f : 1.f));
    e->accept();
}
bool Editor::focusNextPrevChild(bool next) {
    if (mode != closed)
        return QWidget::focusNextPrevChild(next);
    focus = focus < 0 ? (next ? 0 : 6) : (focus + (next ? 1 : 6)) % 7;
    setAccessibleName(focus < 4    ? parameters[focus].name
                      : focus == 4 ? "SoundFont programs"
                      : focus == 5 ? "Expansion Pak"
                                   : "Audition A4");
    update();
    return true;
}
void Editor::focusOutEvent(QFocusEvent* e) {
    if (gesture >= 0 && gesture < 4)
        finish(false);
    audition(false);
    QWidget::focusOutEvent(e);
}
void Editor::keyPressEvent(QKeyEvent* e) {
    if (mode != closed || animating) {
        QWidget::keyPressEvent(e);
        return;
    }
    if (e->key() == Qt::Key_Space) {
        if (!e->isAutoRepeat())
            audition(true);
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        if (!e->isAutoRepeat())
            trigger(focus < 0 ? 4 : focus);
        return;
    }
    if (focus >= 0 && focus < 4) {
        const auto k = e->key();
        if (k == Qt::Key_Home) {
            single(focus, parameters[focus].initial);
            return;
        }
        if (k == Qt::Key_Right || k == Qt::Key_Up || k == Qt::Key_Left || k == Qt::Key_Down) {
            single(focus, values[focus] + ((k == Qt::Key_Right || k == Qt::Key_Up) ? 1 : -1) *
                                              (e->modifiers() & Qt::ShiftModifier ? .1f : 1.f));
            return;
        }
    }
    QWidget::keyPressEvent(e);
}
void Editor::keyReleaseEvent(QKeyEvent* e) {
    if (!e->isAutoRepeat() &&
        (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter))
        audition(false);
    else
        QWidget::keyReleaseEvent(e);
}
} // namespace ivory::ui
