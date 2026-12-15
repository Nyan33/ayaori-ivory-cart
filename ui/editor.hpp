// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp/contract.hpp"
#include "sdk/ay_editor_media_v1.h"
#include "scene.hpp"
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
class QLineEdit;
class QFrame;
class QLabel;
class QPushButton;
class QSlider;
class QComboBox;
namespace ivory::ui {
class ChoiceList;
class Editor final : public QWidget {
  public:
    Editor(const AyEditorHostV1&, const AyEditorMediaV1*);
    ~Editor() override;
    enum Mode { closed, library, settings };
    static constexpr int cardControl = 4, pakControl = 5, listenControl = 6;

  protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    bool focusNextPrevChild(bool next) override;

  private:
    AyEditorHostV1 host;
    AyEditorMediaV1 media{};
    AyMediaHeaderV1 identity{};
    Scene scene;
    Values values{};
    QImage frame;
    QFrame *picker{}, *pak{};
    QLineEdit* search{};
    ChoiceList* choices{};
    QLabel *bankName{}, *feedback{};
    QPushButton* open{};
    std::array<QSlider*, 3> sliders{};
    std::array<QLabel*, 3> readouts{};
    QComboBox* voiceLimit{};
    QString display, number;
    QTimer poll, motion, clearFeedback, stopPreview;
    QElapsedTimer clock;
    Mode mode = closed;
    float openness = 0, from = 0, to = 0;
    bool animating = false, holding = false;
    int hover = -1, focus = -1, gesture = -1, playing = -1;
    qreal anchorY = 0;
    float anchorValue = 0;
    void buildPicker();
    void buildSettings();
    void refresh();
    void updateDisplay();
    void message(const QString&);
    void selectProgram(int value);
    void previewProgram(int value);
    void cancelPreview();
    void openBank();
    void cleanUp();
    void toggle(Mode);
    void reveal(bool);
    void animate();
    void placePanels();
    void updateSettings();
    void begin(int index);
    void change(float value);
    void finish(bool commit);
    void single(int index, float value);
    void audition(bool pressed);
    QRectF viewport() const;
    QPointF canvas(QPointF p) const;
    QRectF gear() const;
    int target(QPointF local) const;
    void trigger(int index);
};
} // namespace ivory::ui
