// SPDX-License-Identifier: AGPL-3.0-only
#include "choice.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <algorithm>
namespace ivory::ui {
namespace {
constexpr int code = Qt::UserRole + 1, serial = Qt::UserRole + 2;
class Row final : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {160, 40}; }
    void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& item) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const auto r = o.rect.adjusted(1, 1, -1, -1);
        const bool active = o.state & QStyle::State_Selected, hover = o.state & QStyle::State_MouseOver;
        QLinearGradient bg(r.topLeft(), r.bottomLeft());
        bg.setColorAt(0, active ? QColor(64, 94, 117) : hover ? QColor(52, 71, 91) : QColor(35, 49, 65));
        bg.setColorAt(1, active ? QColor(42, 70, 94) : hover ? QColor(38, 54, 72) : QColor(24, 36, 49));
        p->setBrush(bg);
        p->setPen(active ? QColor("#9beafe") : QColor(39, 53, 69));
        p->drawRoundedRect(r, 4, 4);
        const int right = r.right() - 39;
        p->setPen(QColor(13, 25, 36));
        p->drawLine(right, r.top() + 7, right, r.bottom() - 7);
        p->setBrush(QColor(149, 226, 250));
        p->setPen(Qt::NoPen);
        const auto x = right + 17, y = r.center().y();
        p->drawPolygon(QPolygon{{x, y - 6}, {x + 10, y}, {x, y + 6}});
        auto font = o.font;
        font.setPixelSize(13);
        p->setFont(font);
        const auto inset = r.width() < 350 ? 8 : 17;
        const QRect label = r.adjusted(inset, 0, -135, 0);
        p->setPen(QColor("#f0f6ff"));
        p->drawText(label, Qt::AlignVCenter | Qt::AlignLeft,
                    p->fontMetrics().elidedText(item.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                                label.width()));
        font.setStyleHint(QFont::Monospace);
        font.setPixelSize(12);
        p->setFont(font);
        p->setPen(QColor("#c1d9e7"));
        p->drawText(QRect(right - 108, r.top(), 95, r.height()), Qt::AlignRight | Qt::AlignVCenter,
                    item.data(code).toString());
        p->restore();
    }
};
} // namespace
Bank::Bank(QObject* parent) : QAbstractListModel(parent) {}
int Bank::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(view.size());
}
QVariant Bank::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() < 0 || size_t(i.row()) >= view.size())
        return {};
    const auto& p = programs[view[size_t(i.row())]];
    if (role == Qt::DisplayRole)
        return p.label;
    if (role == Qt::ToolTipRole || role == Qt::AccessibleTextRole)
        return p.label + "  " + p.number;
    if (role == code)
        return p.number;
    if (role == serial)
        return p.id;
    return {};
}
void Bank::replace(std::vector<Program> data) {
    programs = std::move(data);
    filter(needle);
}
void Bank::filter(const QString& text) {
    beginResetModel();
    needle = text.trimmed();
    view.clear();
    for (size_t i = 0; i < programs.size(); ++i) {
        auto& p = programs[i];
        if (needle.isEmpty() || p.label.contains(needle, Qt::CaseInsensitive) || p.number.contains(needle))
            view.push_back(int(i));
    }
    endResetModel();
}
const Program* Bank::find(int value) const {
    const auto it =
        std::find_if(programs.begin(), programs.end(), [&](const Program& p) { return p.id == value; });
    return it == programs.end() ? nullptr : &*it;
}
int Bank::row(int value) const {
    auto it = std::find_if(view.begin(), view.end(), [&](int i) { return programs[i].id == value; });
    return it == view.end() ? -1 : int(it - view.begin());
}
ChoiceList::ChoiceList(QWidget* parent) : QListView(parent), bank(new Bank(this)) {
    setObjectName("programs");
    setAccessibleName("SoundFont programs");
    setModel(bank);
    setItemDelegate(new Row(this));
    setMouseTracking(true);
    setEditTriggers(NoEditTriggers);
    setUniformItemSizes(true);
    setVerticalScrollMode(ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(SingleSelection);
}
void ChoiceList::position(int id) {
    auto index = bank->index(bank->row(id), 0);
    setCurrentIndex(index);
    if (index.isValid())
        scrollTo(index, PositionAtCenter);
}
void ChoiceList::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Space || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return) {
        if (!e->isAutoRepeat() && currentIndex().isValid()) {
            const auto value = currentIndex().data(serial).toInt();
            if (e->key() == Qt::Key_Space)
                previewProgram(value);
            else
                selectProgram(value);
        }
        e->accept();
        return;
    }
    QListView::keyPressEvent(e);
}
void ChoiceList::mousePressEvent(QMouseEvent* e) {
    start = e->pos();
    press = indexAt(start);
    QListView::mousePressEvent(e);
}
void ChoiceList::mouseReleaseEvent(QMouseEvent* e) {
    QListView::mouseReleaseEvent(e);
    auto index = indexAt(e->pos());
    if (!index.isValid() || index != press ||
        (start - e->pos()).manhattanLength() > QApplication::startDragDistance())
        return;
    const auto key = index.data(serial).toInt();
    if (e->button() == Qt::RightButton ||
        (e->button() == Qt::LeftButton && e->pos().x() > visualRect(index).right() - 40))
        previewProgram(key);
    else if (e->button() == Qt::LeftButton)
        selectProgram(key);
}
void ChoiceList::paintEvent(QPaintEvent* e) {
    QListView::paintEvent(e);
    if (!bank->rowCount()) {
        QPainter p(viewport());
        p.setPen(QColor("#becdda"));
        p.drawText(viewport()->rect(), Qt::AlignCenter, "No matching programs");
    }
}
} // namespace ivory::ui
