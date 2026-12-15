// SPDX-License-Identifier: AGPL-3.0-only
// Minimal test host. It opens both binaries from an actual installed package.
// This is not Studio and does not imply any Studio version supports AY_MEDIA.
#include "module.hpp"
#include "sdk/ay_editor_media_v1.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QSlider>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#ifdef IVORY_LAB_AUDIO
#include <QAudioSink>
#include <QBuffer>
#include <QMediaDevices>
#endif
#include <cmath>
#include <cstring>
#include <iostream>

namespace {
using namespace ivory;
using State = std::array<uint8_t, stateBytes>;
struct Host {
    const AyPluginV2& api;
    const AyTelemetryV1& telemetry;
    Font::Ptr bank;
    std::unique_ptr<Instrument> instrument;
    State before{};
    std::vector<State> undo;
    uint64_t instance = 101, revision = 1;
    uint32_t editID = 0, playing = 0;
    int rowsRead = 0, starts = 0, stops = 0, choses = 0, failures = 0;
    bool useDialog = false, missing = false;
    QString inputPath, label;
    float peak = 0;
#ifdef IVORY_LAB_AUDIO
    std::unique_ptr<QBuffer> buffer;
    std::unique_ptr<QAudioSink> sink;
#endif
    explicit Host(Module& lib)
        : api(*lib.get<AyEntryV2>("ayaori_plugin_v2")(2)),
          telemetry(*lib.get<AyTelemetryEntryV1>("ayaori_telemetry_v1")(1)),
          instrument(std::make_unique<Instrument>(api, 48000)) {}
    void load(const QString& path, bool relink = false) {
        QFile sf(path);
        VERIFY(sf.open(QIODevice::ReadOnly) && sf.size() >= 12 && sf.size() <= Font::MaxFileBytes);
        const auto data = sf.readAll();
        const auto* start = reinterpret_cast<const uint8_t*>(data.constData());
        auto candidate = Font::parse({start, start + data.size()});
        const auto binding = media(candidate->bytes());
        auto next = std::make_unique<Instrument>(api, 48000);
        if (relink) {
            auto s = instrument->save();
            VERIFY(api.load(next->handle, s.data(), s.size()) == AY_OK);
        } else
            for (unsigned i = 0; i < preset; ++i)
                next->set(i, instrument->value(i));
        VERIFY(api.bind(next->handle, &binding) == AY_OK);
        instrument = std::move(next);
        bank = std::move(candidate);
        label = QFileInfo(path).fileName();
        ++revision;
        undo.clear();
        missing = false;
    }
    void lose() {
        VERIFY(bank && api.bind(instrument->handle, nullptr) == AY_OK);
        missing = true;
        bank.reset();
        ++revision;
    }
    void undoChange() {
        VERIFY(!undo.empty());
        const auto& state = undo.back();
        VERIFY(api.load(instrument->handle, state.data(), state.size()) == AY_OK);
        undo.pop_back();
    }
    bool valid(uint64_t a, uint64_t b) const { return a == instance && b == revision; }
    static Host& self(void* p) { return *static_cast<Host*>(p); }
    static int32_t read(void* ctx, uint32_t id, float* dst) {
        auto& h = self(ctx);
        return h.api.get(h.instrument->handle, id, dst) == AY_OK;
    }
    static int32_t edit(void* ctx, uint32_t gesture, uint32_t id, float v) try {
        auto& h = self(ctx);
        if (gesture == AY_EDIT_BEGIN && h.editID == 0) {
            h.editID = id;
            h.before = h.instrument->save();
            return 1;
        }
        if (h.editID != id)
            return 0;
        if (gesture == AY_EDIT_SET)
            return h.api.set(h.instrument->handle, id, v) == AY_OK;
        h.editID = 0;
        if (gesture == AY_EDIT_CANCEL)
            return h.api.load(h.instrument->handle, h.before.data(), h.before.size()) == AY_OK;
        if (gesture != AY_EDIT_END)
            return 0;
        if (h.before != h.instrument->save())
            h.undo.push_back(h.before);
        return 1;
    } catch (...) {
        ++self(ctx).failures;
        return 0;
    }
    void sound(uint32_t number, uint32_t note, float velocity) {
        VERIFY(bank);
        Instrument voice(api, 48000);
        const auto binding = media(bank->bytes());
        VERIFY(api.bind(voice.handle, &binding) == AY_OK);
        for (unsigned i = 0; i < preset; ++i)
            voice.set(i, instrument->value(i));
        voice.set(preset, float(number));
        std::vector<float> out(2 * 48000);
        peak = 0;
        for (unsigned pos = 0; pos < 48000;) {
            const auto n = std::min(256u, 48000 - pos);
            AyEvent event{0, pos == 0 ? AY_ON : AY_OFF, 0, 9, 0, float(note), pos == 0 ? velocity : 0, 0};
            const bool edge = pos == 0 || pos == 28672;
            AyBlockV2 block{sizeof(AyBlockV2), n, pos, nullptr, out.data() + pos * 2, edge ? &event : nullptr,
                            unsigned(edge),    0};
            VERIFY(api.process(voice.handle, &block) == AY_OK);
            pos += n;
        }
        for (const auto x : out) {
            VERIFY(std::isfinite(x));
            peak = std::max(std::abs(x), peak);
        }
#ifdef IVORY_LAB_AUDIO
        if (useDialog) {
            QAudioFormat f;
            f.setSampleRate(48000);
            f.setChannelCount(2);
            f.setSampleFormat(QAudioFormat::Float);
            auto device = QMediaDevices::defaultAudioOutput();
            VERIFY(!device.isNull() && device.isFormatSupported(f));
            silence();
            buffer = std::make_unique<QBuffer>();
            buffer->setData(reinterpret_cast<const char*>(out.data()), int(out.size() * sizeof(float)));
            VERIFY(buffer->open(QIODevice::ReadOnly));
            sink = std::make_unique<QAudioSink>(device, f);
            sink->start(buffer.get());
        }
#endif
    }
    void silence() {
#ifdef IVORY_LAB_AUDIO
        if (sink)
            sink->reset();
        sink.reset();
        buffer.reset();
#endif
    }
    static int32_t audition(void* ctx, uint32_t id, uint32_t note, float v) try {
        auto& h = self(ctx);
        if (!id || !h.bank)
            return 0;
        if (v > 0) {
            h.sound(uint32_t(h.instrument->value(preset)), note, v);
            h.playing = id;
            ++h.starts;
        } else {
            h.playing = 0;
            h.silence();
            ++h.stops;
        }
        return 1;
    } catch (...) {
        ++self(ctx).failures;
        return 0;
    }
    static uint32_t meters(void* ctx, uint8_t* out, uint32_t cap) {
        auto& h = self(ctx);
        return h.telemetry.capture(h.instrument->handle, out, cap);
    }
    static int32_t header(void* ctx, AyMediaHeaderV1* dst) {
        auto& h = self(ctx);
        *dst = {};
        dst->instance = h.instance;
        dst->revision = h.revision;
        dst->status = h.missing ? AY_MEDIA_MISSING : h.bank ? AY_MEDIA_READY : AY_MEDIA_EMPTY;
        dst->count = h.bank ? uint32_t(h.bank->presets().size()) : 0;
        auto name = h.label.toUtf8();
        std::memcpy(dst->label, name.constData(), std::min(sizeof(dst->label) - 1, size_t(name.size())));
        return 1;
    }
    static int32_t rows(void* ctx, uint64_t instance, uint64_t revision, uint32_t offset, uint32_t n,
                        AyMediaRowV1* page) {
        auto& h = self(ctx);
        if (!h.valid(instance, revision) || !h.bank || n > 128 || offset > h.bank->presets().size() ||
            n > h.bank->presets().size() - offset)
            return 0;
        ++h.rowsRead;
        for (unsigned i = 0; i < n; ++i) {
            const auto& p = h.bank->presets()[offset + i];
            page[i] = {uint32_t(p.bank), uint32_t(p.program), {}};
            std::memcpy(page[i].name, p.name.data(), std::min(p.name.size(), sizeof(page[i].name) - 1));
        }
        return 1;
    }
    static int32_t choose(void* ctx, uint64_t instance, uint64_t revision, uint32_t relink) try {
        auto& h = self(ctx);
        if (!h.valid(instance, revision) || h.editID)
            return -1;
        ++h.choses;
        auto file = h.useDialog ? QFileDialog::getOpenFileName(QApplication::activeWindow(),
                                                               relink ? "Relink SoundFont" : "Open SoundFont",
                                                               {}, "SoundFont 2 (*.sf2 *.SF2)")
                                : h.inputPath;
        if (file.isEmpty())
            return 0;
        if (!h.valid(instance, revision))
            return -1;
        h.load(file, relink != 0);
        return 1;
    } catch (...) {
        return -1;
    }
    static int32_t program(void* ctx, uint64_t instance, uint64_t revision, uint32_t bank, uint32_t program,
                           uint32_t note, float v) try {
        auto& h = self(ctx);
        if (!h.valid(instance, revision))
            return 0;
        if (v > 0) {
            h.sound(bank * 128 + program, note, v);
            ++h.starts;
        } else {
            h.silence();
            ++h.stops;
        }
        return 1;
    } catch (...) {
        ++self(ctx).failures;
        return 0;
    }
};
QWidget* editorWindow() {
    for (auto* w : QApplication::topLevelWidgets())
        if (w->objectName() == "ivoryEditor")
            return w;
    return nullptr;
}
template <class T> T* find(QWidget* w, const char* name) {
    auto* widget = w->findChild<T*>(name);
    VERIFY(widget);
    return widget;
}
void waitFor(std::function<bool()> done) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < 12000)
        QTest::qWait(16);
    VERIFY(done());
}
} // namespace
int main(int argc, char** argv) try {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    VERIFY(argc >= 2);
    auto path = std::filesystem::path(argv[1]);
    Module processor(path / MODULE_NAME), editor(path / EDITOR_NAME);
    auto entry = editor.get<AyEditorEntryV1>("ayaori_editor_v1");
    auto factory = editor.get<AyCreateMediaEditorV1>("ayaori_editor_media_v1");
    auto* ui = entry(1);
    VERIFY(ui && ui->abi == 1 && ui->size == sizeof(*ui) && !entry(0));
    Host h(processor);
    VERIFY(!std::strcmp(ui->id, h.api.id) && ui->meterBytes == sizeof(Meters));
    QFile file(QDir(QString::fromLocal8Bit(argv[1])).filePath("resources/ivory/IvoryCart.glb"));
    VERIFY(file.open(QIODevice::ReadOnly));
    auto bytes = file.readAll();
    AyEditorHostV1 callbacks{1,
                             sizeof(AyEditorHostV1),
                             &h,
                             Host::read,
                             Host::edit,
                             Host::audition,
                             Host::meters,
                             reinterpret_cast<const uint8_t*>(bytes.constData()),
                             uint32_t(bytes.size()),
                             0};
    AyEditorMediaV1 bridge{
        1, sizeof(AyEditorMediaV1), &h, Host::header, Host::rows, Host::choose, Host::program};
    auto broken = bridge;
    broken.abi = 2;
    VERIFY(!factory(&callbacks, nullptr) && !factory(&callbacks, &broken) && !factory(nullptr, &bridge));
    auto damaged = callbacks;
    damaged.assetBytes -= 1;
    VERIFY(!ui->create(&damaged));
    auto basic = ui->create(&callbacks);
    VERIFY(basic);
    ui->destroy(basic);
    QTemporaryDir temp;
    VERIFY(temp.isValid());
    QDir captures;
    bool save = false;
    for (int i = 2; i < argc; ++i) {
        std::string option = argv[i];
        if (option == "--interactive")
            h.useDialog = true;
        else if (option == "--capture" && i + 1 < argc) {
            captures = QDir(QString::fromLocal8Bit(argv[++i]));
            VERIFY(captures.mkpath("."));
            save = true;
        } else if (option == "--bank" && i + 1 < argc)
            h.inputPath = QString::fromLocal8Bit(argv[++i]);
        else
            return 2;
    }
    const bool selfTest = h.inputPath.isEmpty();
    if (!h.useDialog && selfTest) {
        h.inputPath = temp.filePath("Thread Studies.sf2");
        QFile sf(h.inputPath);
        VERIFY(sf.open(QIODevice::WriteOnly));
        const auto testBank = ayaori::devices::factoryBank();
        VERIFY(sf.write(reinterpret_cast<const char*>(testBank.data()), testBank.size()) ==
               qint64(testBank.size()));
        sf.close();
    }
    if (h.useDialog && !h.inputPath.isEmpty())
        h.load(h.inputPath);
    // Even a failed assertion must destroy the window before the host
    // callbacks and binary module disappear.
    std::unique_ptr<void, decltype(ui->destroy)> held(factory(&callbacks, &bridge), ui->destroy);
    auto* handle = held.get();
    VERIFY(handle && !ui->visible(handle) && ui->show(handle));
    auto* w = editorWindow();
    VERIFY(w);
    w->resize(960, 600);
    QApplication::processEvents();
    if (h.useDialog) {
        QTimer timer;
        timer.setInterval(100);
        QObject::connect(&timer, &QTimer::timeout, w, [&] {
            if (!ui->visible(handle))
                app.quit();
        });
        timer.start();
        int code = app.exec();
        held.reset();
        return code;
    }
    auto capture = [&](QString name) {
        QApplication::processEvents();
        if (save)
            VERIFY(w->grab().save(captures.filePath(name + ".png")));
    };
    auto* list = find<QListView>(w, "programs");
    auto* input = find<QLineEdit>(w, "search");
    auto* opener = find<QPushButton>(w, "open");
    auto* tune = find<QSlider>(w, "control0");
    auto click = [&](int x, int y) { QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, QPoint(x, y)); };
    auto closeSheet = [&] {
        QTest::keyClick(w, Qt::Key_Escape);
        waitFor([&] { return !list->isVisible() && !tune->isVisible(); });
        waitFor([&] { return !w->property("transitionActive").toBool(); });
    };
    capture("empty");
    click(453, 188);
    waitFor([&] { return opener->isVisible(); });
    VERIFY(list->model()->rowCount() == 0);
    QTest::mouseClick(opener, Qt::LeftButton);
    waitFor([&] { return h.bank && list->model()->rowCount() > 0; });
    VERIFY(h.choses == 1 && h.rowsRead == int((h.bank->presets().size() + 127) / 128));
    VERIFY(size_t(list->model()->rowCount()) == h.bank->presets().size());
    if (!selfTest) {
        capture("bank");
        list->scrollToBottom();
        QApplication::processEvents();
        VERIFY(list->visualRect(list->model()->index(list->model()->rowCount() - 1, 0))
                   .intersects(list->viewport()->rect()));
        std::cout << h.bank->presets().size() << " programs in " << h.rowsRead << " pages\n";
        held.reset();
        return 0;
    }
    capture("cartridge");
    auto initial = h.instrument->save();
    QTest::keyClicks(input, "001:007");
    VERIFY(list->model()->rowCount() == 1);
    auto r = list->visualRect(list->model()->index(0, 0));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      QPoint(r.right() - 20, r.center().y()));
    VERIFY(h.starts == 1 && h.peak > .001f && h.instrument->save() == initial && h.undo.empty());
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, r.center());
    waitFor([&] { return !list->isVisible() && h.instrument->value(preset) == 135; });
    waitFor([&] { return !w->property("transitionActive").toBool(); });
    VERIFY(h.undo.size() == 1 && h.stops == 1);
    QTest::mouseMove(w, QPoint(210, 165));
    capture("ivory-cart");
    QTest::keyPress(w, Qt::Key_Space);
    VERIFY(h.peak > .001f && h.playing);
    QTest::keyRelease(w, Qt::Key_Space);
    VERIFY(!h.playing && h.stops == 2);
    const auto selected = h.instrument->save();
    for (auto point : {QPoint(296, 460), QPoint(431, 440), QPoint(624, 425), QPoint(763, 420)}) {
        const auto size = h.undo.size();
        QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, point);
        VERIFY(h.editID >= firstID && h.editID < firstID + 4);
        const int distance = h.editID == firstID + cutoff ? 25 : -25;
        QTest::mouseMove(w, point + QPoint(0, distance));
        QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, point + QPoint(0, distance));
        VERIFY(!h.editID && h.undo.size() == size + 1 && h.instrument->save() != selected);
        h.undoChange();
        QTest::qWait(145);
        VERIFY(h.instrument->save() == selected);
    }
    click(919, 38);
    waitFor([&] { return tune->isVisible(); });
    capture("expansion-pak");
    const auto last = h.instrument->value(transpose);
    QTest::keyClick(tune, Qt::Key_Right);
    VERIFY(h.instrument->value(transpose) > last);
    closeSheet();
    h.lose();
    waitFor([&] { return opener->text().startsWith("Relink"); });
    click(454, 168);
    waitFor([&] { return opener->isVisible(); });
    VERIFY(opener->text().startsWith("Relink"));
    QTest::mouseClick(opener, Qt::LeftButton);
    VERIFY(!h.missing && h.instrument->value(preset) == 135);
    closeSheet();
    for (QSize size : {QSize(320, 220), QSize(640, 400), QSize(820, 520), QSize(960, 600)}) {
        w->resize(size);
        QApplication::processEvents();
        click(size.width() / 2, int(size.height() * .31));
        waitFor([&] { return opener->isVisible(); });
        VERIFY(w->rect().contains(opener->mapTo(w, opener->rect().center())));
        VERIFY(w->rect().contains(list->mapTo(w, list->rect().center())));
        if (size.width() == 320)
            capture("compact");
        closeSheet();
    }
    QTest::keyPress(w, Qt::Key_Space);
    VERIFY(h.playing);
    ui->close(handle);
    VERIFY(!h.playing && !ui->visible(handle) && ui->show(handle));
    ui->close(handle);
    held.reset();
    VERIFY(!editorWindow() && !h.failures);
    std::cout << "Program search/preview, edit, undo, all four dials, Pak, relink, four sizes and close OK\n";
    return 0;
} catch (std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
