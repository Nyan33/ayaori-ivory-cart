// SPDX-License-Identifier: AGPL-3.0-only
#include "editor.hpp"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QFontDatabase>
#include <algorithm>
#include <cmath>
namespace ivory::ui {
void Editor::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#101823"));
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto view = viewport();
    if (frame.isNull()) {
        Pose pose;
        for (int i = 0; i < 4; ++i) {
            const auto& prm = parameters[i];
            pose.levels[i] = (values[i] - prm.minimum) / (prm.maximum - prm.minimum);
        }
        if (mode == library)
            pose.card = 31 * openness;
        if (mode == settings)
            pose.pak = 29 * openness;
        try {
            frame = scene.render(1920, pose, openness > .82f);
        } catch (...) {
            p.setPen(Qt::white);
            p.drawText(rect(), Qt::AlignCenter, "Cannot render the instrument");
            return;
        }
    }
    p.drawImage(view, frame);
    p.save();
    const auto scale = view.width() / 960.;
    p.translate(view.topLeft());
    p.scale(scale, scale);
    if (openness < .82f) {
        const auto pos = Scene::map({0, -43, 52.3f});
        p.save();
        p.translate(pos);
        p.rotate(-4.72);
        auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPixelSize(13);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        const int active = gesture >= 0 && gesture < 4 ? gesture : (hover >= 0 && hover < 4 ? hover : -1);
        QString left = display, right = number;
        if (active >= 0) {
            left = parameters[active].name;
            const auto value = values[active];
            if (active == volume)
                right = value <= -60 ? "Mute" : QString::number(value, 'f', 1) + " dB";
            else if (active == balance)
                right = qRound(value) == 0
                            ? "Center"
                            : QString::number(qRound(std::abs(value))) + (value < 0 ? " L" : " R");
            else
                right = QString::number(qRound(value)) + "%";
        }
        p.setPen(holding ? QColor("#8adffd") : QColor("#ecf5ff"));
        p.drawText(QRect(-115, -11, 156, 22), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(left, Qt::ElideRight, 154));
        p.setPen(QColor("#ffd488"));
        font.setPixelSize(12);
        p.setFont(font);
        p.drawText(QRect(42, -11, 72, 22), Qt::AlignVCenter | Qt::AlignRight, right);
        p.restore();
    }
    if (animating && to == 0 && mode != closed) {
        p.save();
        p.setPen(Qt::NoPen);
        const auto center = mode == library ? QPointF(454, 238) : QPointF(484, 286);
        for (int j = 0; j < 20; ++j) {
            const auto theta = j * 2.39996;
            const auto speed = (j % 7) * 7 + 15;
            const QPointF point =
                center +
                QPointF(std::cos(theta) * (speed + 90), std::sin(theta) * speed - 34) * (1 - openness);
            p.setBrush(QColor(j % 2 ? "#ffd397" : "#b3ebff"));
            p.setOpacity(std::sin(openness * 3.14159265));
            p.drawEllipse(point, 1.35 + (j % 3) * .51, 1.35 + (j % 3) * .51);
        }
        p.restore();
    }
    if (mode == closed && focus >= 0) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#ffcc7b"), 2.5 / scale));
        if (focus < 4)
            p.drawEllipse(Scene::knob(focus), 37, 37);
        else if (focus == 4)
            p.drawRoundedRect(QRectF(291, 92, 327, 178), 9, 9);
        else if (focus == 5)
            p.drawRoundedRect(QRectF(395, 241, 185, 76), 9, 9);
        else
            p.drawRoundedRect(QRectF(369, 301, 275, 61), 9, 9);
    }
    p.restore();
    if (mode != closed)
        return;
    const auto r = gear();
    QLinearGradient bg(r.topLeft(), r.bottomLeft());
    bg.setColorAt(0, QColor(66, 69, 78));
    bg.setColorAt(1, QColor(29, 31, 37));
    p.setBrush(bg);
    p.setPen(QColor(104, 104, 108));
    p.drawRoundedRect(r, 11, 11);
    p.setPen(Qt::NoPen);
    p.setBrush(hover == pakControl ? QColor(175, 228, 251) : QColor(231, 237, 245));
    p.translate(r.center());
    p.scale(r.width() / 41, r.height() / 41);
    QPainterPath gear;
    gear.setFillRule(Qt::WindingFill);
    gear.addEllipse(QPointF(0, 0), 9, 9);
    for (int j = 0; j < 8; ++j) {
        QTransform t;
        t.rotate(j * 45.);
        gear.addPolygon(t.map(QPolygonF(QRectF(-2.2, -11.2, 4.4, 4.5))));
    }
    QPainterPath inner;
    inner.addEllipse(QPointF(0, 0), 4.6, 4.6);
    p.drawPath(gear.subtracted(inner));
}
} // namespace ivory::ui
