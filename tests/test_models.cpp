// Teacher model runner: venv setup, local commands, stdout mode, failures, remote auth modes.
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

#include "ai/ModelRunner.h"

using namespace lablee;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString src = LABLEE_SOURCE_DIR;
    QTemporaryDir tmp;
    QImage img(300, 200, QImage::Format_RGB32);
    img.fill(Qt::gray);
    const QString imgPath = tmp.path() + "/t.png";
    img.save(imgPath);
    LabelSet ls;

    // 1. Local profile with its own venv: setup creates it, command runs through its python.
    ModelProfile local;
    local.name = "mock";
    local.venvDir = tmp.path() + "/venv";
    local.setupCommands = "# create the environment\n{sys_python} -m venv {venv}\n{python} -c \"print('setup ok')\"";
    local.command = "{python} " + src + "/examples/teacher_mock.py --image {image} --out {output} --conf {conf}";
    local.confidence = 0.25;
    QString log, err;
    CHECK(ModelRunner::runSetup(local, [&](const QString& s) { log += s; }, &err));
    CHECK(QFile::exists(ModelRunner::venvPython(local.venvDir)));
    CHECK(log.contains("setup ok"));
    ModelResult r = ModelRunner::predict(local, imgPath, ls, true);
    CHECK(r.ok);
    CHECK(r.items.size() == 2);  // the 0.05 detection is filtered by the confidence threshold
    CHECK(ls.names.contains("cat") && ls.names.contains("dog"));
    CHECK(r.items.size() >= 1 && r.items[0].type == ShapeType::Box && r.items[0].score > 0.9);
    std::printf("local venv ok (%s)\n", qPrintable(ModelRunner::venvPython(local.venvDir)));

    // Unknown classes are dropped when adding new classes is off.
    LabelSet strict;
    strict.names = {"cat"};
    r = ModelRunner::predict(local, imgPath, strict, false);
    CHECK(r.ok && r.items.size() == 1 && strict.names.size() == 1);

    // 2. Output formats other than JSON go through the dataset readers.
    ModelProfile yolo = local;
    yolo.command += " --format yolo";
    yolo.outputFormat = "yolo";
    LabelSet l2;
    l2.names = {"cat"};
    r = ModelRunner::predict(yolo, imgPath, l2, true);
    CHECK(r.ok && r.items.size() == 1 && r.items[0].type == ShapeType::Box);

    // 3. stdout mode: no {output} in the command.
    ModelProfile so = local;
    so.command = "{python} " + src + "/examples/teacher_mock.py --image {image}";
    LabelSet l3;
    r = ModelRunner::predict(so, imgPath, l3, true);
    CHECK(r.ok && r.items.size() == 2);

    // 4. A crashing command reports stderr.
    ModelProfile bad = local;
    bad.command += " --fail";
    r = ModelRunner::predict(bad, imgPath, l3, true);
    CHECK(!r.ok && r.error.contains("simulated model crash"));

    // 5. Missing secrets are reported by name and nothing runs.
    ModelProfile env = local;
    env.envVars = "TOKEN=${LABLEE_NOT_SET_ANYWHERE}";
    r = ModelRunner::predict(env, imgPath, l3, true);
    CHECK(!r.ok && r.error.contains("LABLEE_NOT_SET_ANYWHERE"));

    // 6. Remote endpoint with bearer auth from the environment, three body modes, query-key auth.
    const int port = 18080 + (QCoreApplication::applicationPid() % 500);
    QProcess server;
    server.start(ModelRunner::systemPython(), {src + "/examples/mock_server.py", QString::number(port)});
    CHECK(server.waitForStarted());
    QElapsedTimer t;
    t.start();
    for (;;) {
        QTcpSocket s;
        s.connectToHost("127.0.0.1", port);
        if (s.waitForConnected(200)) break;
        if (t.elapsed() > 8000) { std::printf("server did not start\n"); return 1; }
    }
    qputenv("LABLEE_TEST_KEY", "secret123");
    ModelProfile remote;
    remote.kind = ModelProfile::Remote;
    remote.url = QString("http://127.0.0.1:%1/predict").arg(port);
    remote.headers = "Authorization: Bearer ${LABLEE_TEST_KEY}";
    remote.confidence = 0.3;
    LabelSet l4;
    for (const char* mode : {"multipart", "base64json", "raw"}) {
        remote.bodyMode = mode;
        r = ModelRunner::predict(remote, imgPath, l4, true);
        if (!r.ok) std::printf("  %s: %s\n", mode, qPrintable(r.error));
        CHECK(r.ok);
        CHECK(r.items.size() == 2);  // person (center based xywh) + car (bbox xyxy); the 0.10 one is filtered
        if (r.items.size() == 2) {
            const QRectF b = r.items[0].bounds();
            CHECK(std::abs(b.left() - 70) < 1e-6 && std::abs(b.width() - 60) < 1e-6);
        }
    }
    ModelProfile query = remote;
    query.headers.clear();
    query.url += "?api_key=${LABLEE_TEST_KEY}";
    CHECK(ModelRunner::predict(query, imgPath, l4, true).ok);

    ModelProfile noauth = remote;
    noauth.headers.clear();
    r = ModelRunner::predict(noauth, imgPath, l4, true);
    CHECK(!r.ok && r.error.contains("401"));

    qunsetenv("LABLEE_TEST_KEY");
    r = ModelRunner::predict(remote, imgPath, l4, true);
    CHECK(!r.ok && r.error.contains("LABLEE_TEST_KEY"));

    server.kill();
    server.waitForFinished(2000);
    std::printf(failures ? "model tests FAILED\n" : "model tests ok\n");
    return failures ? 1 : 0;
}
