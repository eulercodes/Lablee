#include "ModelRunner.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include "formats/Formats.h"

namespace lablee {

// ---------------------------------------------------------------- profile persistence

QJsonObject ModelProfile::toJson() const {
    return {{"name", name}, {"kind", kind == Local ? "local" : "remote"}, {"venvDir", venvDir}, {"workDir", workDir},
            {"setupCommands", setupCommands}, {"command", command}, {"envVars", envVars}, {"url", url}, {"method", method},
            {"bodyMode", bodyMode}, {"fileField", fileField}, {"headers", headers}, {"extraFields", extraFields},
            {"outputFormat", outputFormat}, {"confidence", confidence}, {"timeoutSec", timeoutSec}};
}

ModelProfile ModelProfile::fromJson(const QJsonObject& o) {
    ModelProfile p;
    p.name = o["name"].toString(p.name);
    p.kind = o["kind"].toString() == "remote" ? Remote : Local;
    p.venvDir = o["venvDir"].toString();
    p.workDir = o["workDir"].toString();
    p.setupCommands = o["setupCommands"].toString();
    p.command = o["command"].toString();
    p.envVars = o["envVars"].toString();
    p.url = o["url"].toString();
    p.method = o["method"].toString(p.method);
    p.bodyMode = o["bodyMode"].toString(p.bodyMode);
    p.fileField = o["fileField"].toString(p.fileField);
    p.headers = o["headers"].toString();
    p.extraFields = o["extraFields"].toString();
    p.outputFormat = o["outputFormat"].toString(p.outputFormat);
    p.confidence = o["confidence"].toDouble(p.confidence);
    p.timeoutSec = o["timeoutSec"].toInt(p.timeoutSec);
    return p;
}

QList<ModelProfile> ModelProfile::loadAll() {
    QList<ModelProfile> out;
    const QJsonArray arr = QJsonDocument::fromJson(QSettings().value("models/profiles").toByteArray()).array();
    for (const QJsonValue& v : arr) out << fromJson(v.toObject());
    return out;
}

void ModelProfile::saveAll(const QList<ModelProfile>& list) {
    QJsonArray arr;
    for (const ModelProfile& p : list) arr.append(p.toJson());
    QSettings().setValue("models/profiles", QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

namespace ModelRunner {

// ---------------------------------------------------------------- helpers

QString expandEnv(const QString& text, QStringList* missing) {
    static const QRegularExpression re(R"(\$\{([A-Za-z_][A-Za-z0-9_]*)\})");
    QString out;
    int last = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        const QString name = m.captured(1);
        if (!qEnvironmentVariableIsSet(name.toUtf8().constData())) { if (missing) *missing << name; }
        else out += qEnvironmentVariable(name.toUtf8().constData());
        last = m.capturedEnd();
    }
    return out + text.mid(last);
}

QString venvPython(const QString& venv) {
    if (venv.isEmpty()) return {};
#ifdef Q_OS_WIN
    return QDir(venv).filePath("Scripts/python.exe");
#else
    return QDir(venv).filePath("bin/python");
#endif
}

QString systemPython() {
    for (const char* n : {"python3", "python"}) {
        const QString p = QStandardPaths::findExecutable(n);
        if (!p.isEmpty()) return p;
    }
    return "python3";
}

static QStringList lines(const QString& s) {
    QStringList out;
    for (const QString& l : s.split('\n')) if (!l.trimmed().isEmpty() && !l.trimmed().startsWith('#')) out << l.trimmed();
    return out;
}

static QProcessEnvironment buildEnv(const ModelProfile& p, QStringList* missing) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!p.venvDir.isEmpty()) {
#ifdef Q_OS_WIN
        const QString bin = QDir(p.venvDir).filePath("Scripts");
        const QChar sep = ';';
#else
        const QString bin = QDir(p.venvDir).filePath("bin");
        const QChar sep = ':';
#endif
        env.insert("VIRTUAL_ENV", QDir::toNativeSeparators(p.venvDir));
        env.insert("PATH", QDir::toNativeSeparators(bin) + sep + env.value("PATH"));
        env.remove("PYTHONHOME");
    }
    env.insert("PYTHONUNBUFFERED", "1");
    for (const QString& l : lines(p.envVars)) {
        const int eq = l.indexOf('=');
        if (eq > 0) env.insert(l.left(eq).trimmed(), expandEnv(l.mid(eq + 1).trimmed(), missing));
    }
    return env;
}

static QStringList substitute(const QString& templ, const QMap<QString, QString>& vars) {
    QStringList toks = QProcess::splitCommand(templ);
    for (QString& t : toks)
        for (auto it = vars.begin(); it != vars.end(); ++it) t.replace("{" + it.key() + "}", it.value());
    return toks;
}

// Runs a process to completion with timeout and cancellation. Output is returned through stdOut / stdErr.
static bool runProcess(const QStringList& argv, const QProcessEnvironment& env, const QString& workDir, int timeoutSec,
                       const CancelFn& cancelled, QByteArray* stdOut, QString* stdErr, const LogFn& live = {}) {
    if (argv.isEmpty()) { if (stdErr) *stdErr = "Empty command"; return false; }
    QProcess proc;
    proc.setProcessEnvironment(env);
    if (!workDir.isEmpty()) proc.setWorkingDirectory(workDir);
    proc.start(argv.first(), argv.mid(1));
    if (!proc.waitForStarted(5000)) { if (stdErr) *stdErr = "Cannot start '" + argv.first() + "': " + proc.errorString(); return false; }
    QTimer deadline;
    deadline.start(timeoutSec * 1000);
    QByteArray outBuf, errBuf;
    while (proc.state() != QProcess::NotRunning) {
        proc.waitForFinished(100);
        outBuf += proc.readAllStandardOutput();
        const QByteArray e = proc.readAllStandardError();
        errBuf += e;
        if (live) { if (!e.isEmpty()) live(QString::fromLocal8Bit(e)); }
        QCoreApplication::processEvents();
        if (cancelled && cancelled()) { proc.kill(); proc.waitForFinished(2000); if (stdErr) *stdErr = "Cancelled"; return false; }
        if (!deadline.isActive()) { proc.kill(); proc.waitForFinished(2000); if (stdErr) *stdErr = QString("Timed out after %1 s").arg(timeoutSec); return false; }
    }
    outBuf += proc.readAllStandardOutput();
    errBuf += proc.readAllStandardError();
    if (stdOut) *stdOut = outBuf;
    if (stdErr) *stdErr = QString::fromLocal8Bit(errBuf);
    if (live && !outBuf.isEmpty()) live(QString::fromLocal8Bit(outBuf));
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (stdErr) *stdErr = QString("Exit code %1\n%2").arg(proc.exitCode()).arg(stdErr ? *stdErr : QString());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- setup

bool runSetup(const ModelProfile& p, const LogFn& log, QString* err, const CancelFn& cancelled) {
    QStringList missing;
    const QProcessEnvironment env = buildEnv(p, &missing);
    const QMap<QString, QString> vars = {{"python", p.venvDir.isEmpty() ? systemPython() : venvPython(p.venvDir)},
                                         {"sys_python", systemPython()}, {"venv", p.venvDir}, {"workdir", p.workDir}};
    for (const QString& line : lines(p.setupCommands)) {
        if (log) log("$ " + line + "\n");
        QString e;
        QByteArray out;
        if (!runProcess(substitute(line, vars), env, p.workDir, 3600, cancelled, &out, &e, log)) {
            if (err) *err = "Setup step failed: " + line + "\n" + e;
            return false;
        }
    }
    if (log) log("Setup finished.\n");
    return true;
}

// ---------------------------------------------------------------- parsing

static double firstNumber(const QJsonObject& o, std::initializer_list<const char*> keys, double def = -1) {
    for (const char* k : keys) if (o.contains(k) && o[k].isDouble()) return o[k].toDouble();
    return def;
}

static QString classNameOf(const QJsonObject& o, const LabelSet& ls) {
    for (const char* k : {"class", "label", "name", "category", "class_name"}) {
        if (!o.contains(k)) continue;
        if (o[k].isString()) return o[k].toString();
        if (o[k].isDouble()) return ls.name(o[k].toInt());
    }
    return {};
}

QVector<Annotation> parseDetections(const QByteArray& json, LabelSet& ls, bool addNew, double minScore, QString* err) {
    QVector<Annotation> out;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (doc.isNull()) { if (err) *err = "Response is not JSON: " + pe.errorString(); return out; }
    QJsonArray arr;
    if (doc.isArray()) arr = doc.array();
    else for (const char* k : {"objects", "predictions", "detections", "results", "boxes"})
        if (doc.object()[k].isArray()) { arr = doc.object()[k].toArray(); break; }
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        const QString name = classNameOf(o, ls);
        if (name.isEmpty()) continue;
        const double score = firstNumber(o, {"score", "confidence", "conf", "probability"});
        if (score >= 0 && score < minScore) continue;
        const int existing = ls.idFor(name, false);
        if (existing < 0 && !addNew) continue;
        const int cls = ls.idFor(name, true);

        Annotation a;
        bool ok = false;
        const QString type = o["type"].toString();
        if (!type.isEmpty() && o["points"].isArray()) {  // Lablee JSON
            a.type = shapeFromId(type, &ok);
            if (ok) for (const QJsonValue& p : o["points"].toArray()) a.pts << QPointF(p.toArray().at(0).toDouble(), p.toArray().at(1).toDouble());
            ok = ok && !a.pts.isEmpty();
        } else if (o["rbox"].isArray() && o["rbox"].toArray().size() == 5) {  // cx, cy, w, h, degrees
            const QJsonArray r = o["rbox"].toArray();
            a = Annotation::oriented(cls, {QPointF(r[0].toDouble(), r[1].toDouble()), r[2].toDouble(), r[3].toDouble(), r[4].toDouble() * M_PI / 180});
            ok = true;
        } else if (o["polygon"].isArray() || o["points"].isArray() || (o["segmentation"].isArray() && o["segmentation"].toArray().at(0).isDouble())) {
            const QJsonArray pa = o["polygon"].isArray() ? o["polygon"].toArray() : o["points"].isArray() ? o["points"].toArray() : o["segmentation"].toArray();
            QVector<QPointF> p;
            if (!pa.isEmpty() && pa.at(0).isObject()) for (const QJsonValue& q : pa) p << QPointF(q.toObject()["x"].toDouble(), q.toObject()["y"].toDouble());
            else if (!pa.isEmpty() && pa.at(0).isArray()) for (const QJsonValue& q : pa) p << QPointF(q.toArray().at(0).toDouble(), q.toArray().at(1).toDouble());
            else for (int i = 0; i + 1 < pa.size(); i += 2) p << QPointF(pa[i].toDouble(), pa[i + 1].toDouble());
            if (p.size() >= 3) { a = Annotation::polygon(cls, p); ok = true; }
        } else if (o["bbox"].isArray() && o["bbox"].toArray().size() == 4) {  // xyxy
            const QJsonArray b = o["bbox"].toArray();
            a = Annotation::box(cls, QRectF(QPointF(b[0].toDouble(), b[1].toDouble()), QPointF(b[2].toDouble(), b[3].toDouble())));
            ok = true;
        } else if (o.contains("x1") && o.contains("y1") && o.contains("x2") && o.contains("y2")) {
            a = Annotation::box(cls, QRectF(QPointF(o["x1"].toDouble(), o["y1"].toDouble()), QPointF(o["x2"].toDouble(), o["y2"].toDouble())));
            ok = true;
        } else if (o.contains("xmin") && o.contains("ymin") && o.contains("xmax") && o.contains("ymax")) {
            a = Annotation::box(cls, QRectF(QPointF(o["xmin"].toDouble(), o["ymin"].toDouble()), QPointF(o["xmax"].toDouble(), o["ymax"].toDouble())));
            ok = true;
        } else if (o.contains("x") && o.contains("y") && o.contains("width") && o.contains("height")) {  // center based
            const double w = o["width"].toDouble(), h = o["height"].toDouble();
            a = Annotation::box(cls, QRectF(o["x"].toDouble() - w / 2, o["y"].toDouble() - h / 2, w, h));
            ok = true;
        }
        if (!ok) continue;
        a.classId = cls;
        a.score = score;
        out << a;
    }
    return out;
}

// ---------------------------------------------------------------- predict

static ModelResult predictLocal(const ModelProfile& p, const QString& image, LabelSet& ls, bool addNew, const CancelFn& cancelled) {
    ModelResult r;
    if (p.command.trimmed().isEmpty()) { r.error = "No command set"; return r; }
    QTemporaryDir tmp;
    if (!tmp.isValid()) { r.error = "Cannot create temp directory"; return r; }
    const bool jsonOut = p.outputFormat == "lablee";
    const FormatInfo* fi = formatInfo(p.outputFormat);
    const QString out = tmp.path() + "/prediction." + (jsonOut ? "json" : (fi ? fi->ext : "txt"));
    const QString classes = tmp.path() + "/classes.txt";
    QFile cf(classes);
    if (cf.open(QIODevice::WriteOnly | QIODevice::Text)) cf.write((ls.names.join('\n') + '\n').toUtf8());
    cf.close();

    QStringList missing;
    const QProcessEnvironment env = buildEnv(p, &missing);
    if (!missing.isEmpty()) { r.error = "Environment variable(s) not set: " + missing.join(", "); return r; }
    const QMap<QString, QString> vars = {{"python", p.venvDir.isEmpty() ? systemPython() : venvPython(p.venvDir)},
                                         {"sys_python", systemPython()}, {"venv", p.venvDir}, {"workdir", p.workDir},
                                         {"image", image}, {"output", out}, {"conf", QString::number(p.confidence)}, {"classes", classes}};
    QByteArray stdOut;
    QString stdErr;
    if (!runProcess(substitute(p.command, vars), env, p.workDir, p.timeoutSec, cancelled, &stdOut, &stdErr)) { r.error = stdErr.trimmed().right(1500); return r; }
    r.log = stdErr.trimmed().right(500);
    if (!p.command.contains("{output}")) {  // command prints its result instead of writing a file
        QFile f(out);
        if (!f.open(QIODevice::WriteOnly) || f.write(stdOut) < 0) { r.error = "Cannot capture stdout"; return r; }
        f.close();
    }
    if (!QFileInfo::exists(out)) { r.error = "The command did not write " + QFileInfo(out).fileName() + " (use {output} or print to stdout)"; return r; }

    if (jsonOut) {
        QFile f(out);
        f.open(QIODevice::ReadOnly);
        r.items = parseDetections(f.readAll(), ls, addNew, p.confidence, &r.error);
        r.ok = r.error.isEmpty();
        return r;
    }
    QImageReader ir(image);
    ir.setAutoTransform(true);
    ImageDoc d;
    d.path = image;
    d.size = ir.size();
    LabelSet probe = ls;
    if (!readLabels(p.outputFormat, out, d, probe, &r.error)) return r;
    if (!addNew && probe.names.size() > ls.names.size()) {
        QVector<Annotation> keep;
        for (const Annotation& a : d.items) if (a.classId < ls.names.size()) keep << a;
        d.items = keep;
    } else {
        ls = probe;
    }
    r.items = d.items;
    r.ok = true;
    return r;
}

static ModelResult predictRemote(const ModelProfile& p, const QString& image, LabelSet& ls, bool addNew, const CancelFn& cancelled) {
    ModelResult r;
    QStringList missing;
    QString urlText = expandEnv(p.url, &missing);
    urlText.replace("{conf}", QString::number(p.confidence));
    QNetworkRequest req{QUrl(urlText)};
    if (!QUrl(urlText).isValid() || urlText.isEmpty()) { r.error = "Invalid URL"; return r; }
    for (const QString& l : lines(p.headers)) {
        const int c = l.indexOf(':');
        if (c > 0) req.setRawHeader(l.left(c).trimmed().toUtf8(), expandEnv(l.mid(c + 1).trimmed(), &missing).toUtf8());
    }
    if (!missing.isEmpty()) { r.error = "Environment variable(s) not set: " + missing.join(", "); return r; }
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(p.timeoutSec * 1000);

    QFile f(image);
    if (!f.open(QIODevice::ReadOnly)) { r.error = "Cannot read image"; return r; }
    const QByteArray bytes = f.readAll();
    const QString mime = QMimeDatabase().mimeTypeForFile(image).name();
    QMap<QString, QString> extras;
    for (const QString& l : lines(p.extraFields)) {
        const int eq = l.indexOf('=');
        if (eq > 0) extras[l.left(eq).trimmed()] = expandEnv(l.mid(eq + 1).trimmed(), &missing).replace("{conf}", QString::number(p.confidence));
    }

    QNetworkAccessManager nam;
    QNetworkReply* reply = nullptr;
    QHttpMultiPart* mp = nullptr;
    const QByteArray method = p.method.toUpper().toUtf8();
    if (p.bodyMode == "multipart") {
        mp = new QHttpMultiPart(QHttpMultiPart::FormDataType);
        QHttpPart file;
        file.setHeader(QNetworkRequest::ContentTypeHeader, mime);
        file.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QString("form-data; name=\"%1\"; filename=\"%2\"").arg(p.fileField, QFileInfo(image).fileName()));
        file.setBody(bytes);
        mp->append(file);
        for (auto it = extras.begin(); it != extras.end(); ++it) {
            QHttpPart t;
            t.setHeader(QNetworkRequest::ContentDispositionHeader, QString("form-data; name=\"%1\"").arg(it.key()));
            t.setBody(it.value().toUtf8());
            mp->append(t);
        }
        reply = nam.sendCustomRequest(req, method, mp);
        mp->setParent(reply);
    } else if (p.bodyMode == "base64json") {
        QJsonObject body;
        body[p.fileField.isEmpty() ? "image" : p.fileField] = QString::fromLatin1(bytes.toBase64());
        for (auto it = extras.begin(); it != extras.end(); ++it) {
            bool isNum = false;
            const double num = it.value().toDouble(&isNum);
            if (it.value() == "true" || it.value() == "false") body[it.key()] = it.value() == "true";
            else if (isNum) body[it.key()] = num;
            else body[it.key()] = it.value();
        }
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = nam.sendCustomRequest(req, method, QJsonDocument(body).toJson(QJsonDocument::Compact));
    } else {
        req.setHeader(QNetworkRequest::ContentTypeHeader, mime);
        reply = nam.sendCustomRequest(req, method, bytes);
    }

    QEventLoop loop;
    QTimer poll;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] { if (cancelled && cancelled()) { reply->abort(); loop.quit(); } });
    poll.start(100);
    loop.exec();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    r.log = QString("HTTP %1").arg(status);
    if (reply->error() != QNetworkReply::NoError) {
        r.error = QString("%1 (%2)\n%3").arg(reply->errorString()).arg(status).arg(QString::fromUtf8(body.left(300)));
        reply->deleteLater();
        return r;
    }
    reply->deleteLater();
    r.items = parseDetections(body, ls, addNew, p.confidence, &r.error);
    r.ok = r.error.isEmpty();
    return r;
}

ModelResult predict(const ModelProfile& p, const QString& image, LabelSet& ls, bool addNew, const CancelFn& cancelled) {
    return p.kind == ModelProfile::Local ? predictLocal(p, image, ls, addNew, cancelled) : predictRemote(p, image, ls, addNew, cancelled);
}

}  // namespace ModelRunner
}  // namespace lablee
