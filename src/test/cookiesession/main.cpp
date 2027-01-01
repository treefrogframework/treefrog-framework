//
// Tests of the cookie session store. The client has all the data of the session, so it
// must not be able to change the data or to use them after the lifetime. As the settings
// are read only once, this program runs itself again with other settings.
//
#include <TfTest/TfTest>
#include "tsessioncookiestore.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QMessageAuthenticationCode>
#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryDir>

static const QByteArray SECRET = "DqLKxhbDQ34JOLByfPlPjOrOCA9w1K";
constexpr int LIFETIME = 1800;
static QByteArray mode;  // empty, "nosecret" or "nolifetime"


static QByteArray serialize(const QVariantMap &map)
{
    QByteArray data;
    QDataStream ds(&data, QIODevice::WriteOnly);
    ds << map;
    return Tf::lz4Compress(data);
}


static QByteArray hmac(const QByteArray &data, const QByteArray &secret)
{
    return QMessageAuthenticationCode::hash(data, secret, QCryptographicHash::Sha3_256).toBase64();
}


// Creates the value of a cookie that was stored 'age' seconds ago
static QByteArray createCookie(const QVariantMap &map, int age, const QByteArray &secret = SECRET)
{
    const QByteArray data = serialize(map).toBase64() + "_" + QByteArray::number(QDateTime::currentSecsSinceEpoch() - age);
    return data + "_" + hmac(data, secret);
}


class TestCookieSession : public QObject {
    Q_OBJECT
private slots:
    void storeAndFind();
    void invalid_data();
    void invalid();
    void tampered();
    void lifetime_data();
    void lifetime();
    void size_data();
    void size();
    void emptySecret();
};


void TestCookieSession::storeAndFind()
{
    if (mode == "nosecret") {
        QSKIP("Needs the secret");
    }

    TSessionCookieStore store;
    TSession session("0123456789abcdef0123456789abcdef");
    session.insert("user", "alice");
    session.insert("text", QString::fromUtf8("日本語"));
    QVERIFY(store.store(session));

    TSession found = store.find(session.id());
    QCOMPARE(found.value("user").toString(), QString("alice"));
    QCOMPARE(found.value("text").toString(), QString::fromUtf8("日本語"));
    QCOMPARE(found.count(), 2);

    // An empty session has no cookie
    TSession empty("0123456789abcdef0123456789abcdef");
    QVERIFY(store.store(empty));
    QVERIFY(empty.id().isEmpty());
}


void TestCookieSession::invalid_data()
{
    QTest::addColumn<QByteArray>("cookie");

    const QVariantMap map {{"user", "admin"}};
    const QByteArray data = serialize(map);
    const QByteArray time = QByteArray::number(QDateTime::currentSecsSinceEpoch());
    const QByteArray valid = createCookie(map, 0);
    const QByteArrayList parts = valid.split('_');

    QTest::newRow("empty") << QByteArray();
    QTest::newRow("session ID") << QByteArray("0123456789abcdef0123456789abcdef");
    QTest::newRow("separators") << QByteArray("__");
    QTest::newRow("no digest") << parts[0] + "_" + parts[1] + "_";
    QTest::newRow("digest only") << "__" + parts[2];
    QTest::newRow("short digest") << valid.left(valid.length() - 8);
    QTest::newRow("other secret") << createCookie(map, 0, "other");
    QTest::newRow("empty secret") << createCookie(map, 0, "");
    QTest::newRow("new time") << parts[0] + "_" + QByteArray::number(parts[1].toLongLong() + 1) + "_" + parts[2];
    QTest::newRow("version 2.13") << data.toBase64() + "_" + hmac(data, SECRET);
    QTest::newRow("version 2.13 with time") << data.toBase64() + "_" + time + "_" + hmac(data, SECRET);
    QTest::newRow("invalid time") << parts[0] + "_x_" + hmac(parts[0] + "_x", SECRET);
}


void TestCookieSession::invalid()
{
    QFETCH(QByteArray, cookie);

    TSession session = TSessionCookieStore().find(cookie);
    QVERIFY(session.value("user").isNull());
}


// Changes each character
void TestCookieSession::tampered()
{
    const QByteArray cookie = createCookie({{"user", "admin"}}, 0);
    // The last character before the padding '=' has bits that aren't used in Base64
    for (int i = 0; i < cookie.length() - 2; ++i) {
        QByteArray changed = cookie;
        changed[i] = (changed[i] == '1') ? '2' : '1';
        QVERIFY2(TSessionCookieStore().find(changed).value("user").isNull(), qPrintable(QString::number(i)));
    }
}


void TestCookieSession::lifetime_data()
{
    QTest::addColumn<int>("age");
    QTest::addColumn<bool>("valid");

    const bool unlimited = (mode == "nolifetime");
    QTest::newRow("now") << 0 << true;
    QTest::newRow("before the expiration") << LIFETIME - 10 << true;
    QTest::newRow("after the expiration") << LIFETIME + 10 << unlimited;
    QTest::newRow("one year") << 365 * 86400 << unlimited;
    QTest::newRow("clock of another server") << -10 << true;
}


void TestCookieSession::lifetime()
{
    QFETCH(int, age);
    QFETCH(bool, valid);

    if (mode == "nosecret") {
        QSKIP("Needs the secret");
    }
    TSession session = TSessionCookieStore().find(createCookie({{"user", "alice"}}, age));
    QCOMPARE(session.value("user").toString(), valid ? QString("alice") : QString());
}


void TestCookieSession::size_data()
{
    QTest::addColumn<int>("bytes");
    QTest::addColumn<bool>("result");

    QTest::newRow("1000") << 1000 << true;
    QTest::newRow("2900") << 2900 << true;
    QTest::newRow("3100") << 3100 << false;
    QTest::newRow("100000") << 100000 << false;
}


// Browsers ignore a cookie larger than 4096 bytes
void TestCookieSession::size()
{
    QFETCH(int, bytes);
    QFETCH(bool, result);

    if (mode == "nosecret") {
        QSKIP("Needs the secret");
    }
    QByteArray value(bytes, '\0');  // can't be compressed
    for (auto &c : value) {
        c = (char)QRandomGenerator::global()->bounded(256);
    }
    TSession session("id");
    session.insert("value", value);
    QCOMPARE(TSessionCookieStore().store(session), result);
    if (result) {
        QVERIFY(TSession::sessionName().length() + 1 + session.id().length() <= 4096);
        QCOMPARE(TSessionCookieStore().find(session.id()).value("value").toByteArray(), value);
    }
}


// Anyone could create a session
void TestCookieSession::emptySecret()
{
    if (mode != "nosecret") {
        QSKIP("Needs an empty secret");
    }
    TSession session("id");
    session.insert("user", "alice");
    QVERIFY(!TSessionCookieStore().store(session));
    QVERIFY(TSessionCookieStore().find(createCookie({{"user", "admin"}}, 0, "")).value("user").isNull());
}


int main(int argc, char *argv[])
{
    mode = qgetenv("TEST_COOKIE_SESSION");

    // An application root in a temporary directory
    QTemporaryDir root;
    QFile ini(root.filePath("config/application.ini"));
    if (!root.isValid() || !QDir(root.path()).mkpath("config") || !ini.open(QIODevice::WriteOnly)) {
        return 1;
    }
    ini.write("MultiProcessingModule=thread\nSession.Name=TFSESSION\nSession.StoreType=cookie\nSession.CsrfProtectionKey=_csrfId\n");
    ini.write("Session.Secret=" + ((mode == "nosecret") ? QByteArray() : SECRET) + "\n");
    ini.write("Session.GcMaxLifeTime=" + QByteArray::number((mode == "nolifetime") ? 0 : LIFETIME) + "\n");
    ini.close();

    QByteArray path = root.path().toLocal8Bit();
    char *args[] = {argv[0], path.data(), nullptr};
    int count = 2;
    TWebApplication app(count, args);
    Tf::setupSystemLogger(new TStdErrSystemLogger);

    TestCookieSession test;
    int ret = QTest::qExec(&test, argc, argv);

    if (mode.isEmpty()) {
        for (const char *m : {"nosecret", "nolifetime"}) {
            qputenv("TEST_COOKIE_SESSION", m);
            ret += QProcess::execute(app.applicationFilePath());
        }
    }
    return ret;
}

#include "main.moc"
