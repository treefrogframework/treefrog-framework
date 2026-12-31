//
// Tests of the CSRF protection with the methods of HTTP and the method override.
// A server runs in this process and clients access it by raw sockets.
//
#include <TfTest/TfTest>
#include "tthreadapplicationserver.h"
#include "../uringserver/client.h"
#include <TActionController>
#include <THttpRequest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <atomic>

static std::atomic<int> executedCount {0};


class ApplicationController : public TActionController {
    Q_OBJECT
};
T_DEFINE_CONTROLLER(ApplicationController)


class TestController : public ApplicationController {
    Q_OBJECT
public slots:
    void token() { renderText(authenticityToken()); }
    void update()
    {
        executedCount++;
        renderText(QString::number((int)httpRequest().method()) + ":" + httpRequest().formItemValue("f"));
    }
};
T_DEFINE_CONTROLLER(TestController)


class TestCsrfProtection : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void withoutToken_data();
    void withoutToken();
    void withToken_data();
    void withToken();
    void safeMethods_data();
    void safeMethods();

private:
    Response request(const QByteArray &method, const QByteArray &query, const QByteArray &header, const QByteArray &body);

    QByteArray _cookie;
    QByteArray _token;
};


void TestCsrfProtection::initTestCase()
{
    Client client;
    auto res = client.get("/test/token");
    QCOMPARE(res.status, 200);
    _token = res.body;
    const auto pos = res.header.indexOf("TFSESSION=");
    QVERIFY(pos > 0);
    _cookie = res.header.mid(pos, res.header.indexOf(';', pos) - pos);
    QVERIFY(!_token.isEmpty());
}


Response TestCsrfProtection::request(const QByteArray &method, const QByteArray &query, const QByteArray &header, const QByteArray &body)
{
    Client client;
    QByteArray data = method + " /test/update" + query + " HTTP/1.1\r\nHost: x\r\nCookie: " + _cookie + "\r\n" + header;
    if (!body.isEmpty()) {
        data += "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
    }
    client.send(data + "\r\n" + body);
    return client.receive();
}


void TestCsrfProtection::withoutToken_data()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<QByteArray>("header");

    for (const char *method : {"POST", "PUT", "PATCH", "DELETE"}) {
        QTest::newRow(method) << QByteArray(method) << QByteArray() << QByteArray();
    }
    // Overridden by a safe method or a method that isn't one of the above
    for (const char *method : {"get", "GET", "head", "options", "trace", "connect", "query", "put", "delete"}) {
        QTest::newRow(qPrintable(QString("POST _method=%1").arg(method))) << QByteArray("POST") << QByteArray("?_method=") + method << QByteArray();
    }
    QTest::newRow("POST X-HTTP-Method-Override") << QByteArray("POST") << QByteArray() << QByteArray("X-HTTP-Method-Override: GET\r\n");
    QTest::newRow("POST X-METHOD-OVERRIDE") << QByteArray("POST") << QByteArray() << QByteArray("X-METHOD-OVERRIDE: GET\r\n");
    QTest::newRow("DELETE _method=get") << QByteArray("DELETE") << QByteArray("?_method=get") << QByteArray();
    // A link or an image
    for (const char *method : {"post", "put", "patch", "delete"}) {
        QTest::newRow(qPrintable(QString("GET _method=%1").arg(method))) << QByteArray("GET") << QByteArray("?_method=") + method << QByteArray();
    }
}


void TestCsrfProtection::withoutToken()
{
    QFETCH(QByteArray, method);
    QFETCH(QByteArray, query);
    QFETCH(QByteArray, header);

    const QByteArray sep = query.isEmpty() ? "?" : "&";
    const bool hasBody = (method != "GET");
    executedCount = 0;
    auto res = request(method, query, header, hasBody ? "f=attack" : "");
    QVERIFY(res.status != 200);
    res = request(method, query, header, hasBody ? "f=attack&authenticity_token=invalid" : "");
    QVERIFY(res.status != 200);
    res = request(method, query + sep + "authenticity_token=invalid", header, hasBody ? "f=attack" : "");
    QVERIFY(res.status != 200);
    QCOMPARE(executedCount.load(), 0);
}


void TestCsrfProtection::withToken_data()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<int>("result");

    QTest::newRow("POST") << QByteArray("POST") << QByteArray() << (int)Tf::HttpMethod::Post;
    QTest::newRow("PUT") << QByteArray("PUT") << QByteArray() << (int)Tf::HttpMethod::Put;
    QTest::newRow("PATCH") << QByteArray("PATCH") << QByteArray() << (int)Tf::HttpMethod::Patch;
    QTest::newRow("QUERY") << QByteArray("QUERY") << QByteArray() << (int)Tf::HttpMethod::Query;
    QTest::newRow("POST _method=put") << QByteArray("POST") << QByteArray("?_method=put") << (int)Tf::HttpMethod::Put;
    QTest::newRow("POST _method=patch") << QByteArray("POST") << QByteArray("?_method=patch") << (int)Tf::HttpMethod::Patch;
    // Can't be overridden by a safe method
    QTest::newRow("POST _method=get") << QByteArray("POST") << QByteArray("?_method=get") << (int)Tf::HttpMethod::Post;
    QTest::newRow("POST _method=head") << QByteArray("POST") << QByteArray("?_method=head") << (int)Tf::HttpMethod::Post;
    QTest::newRow("PUT _method=options") << QByteArray("PUT") << QByteArray("?_method=options") << (int)Tf::HttpMethod::Put;
}


void TestCsrfProtection::withToken()
{
    QFETCH(QByteArray, method);
    QFETCH(QByteArray, query);
    QFETCH(int, result);

    auto res = request(method, query, "", "f=ok&authenticity_token=" + _token);
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, QByteArray::number(result) + ":ok");
}


void TestCsrfProtection::safeMethods_data()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<int>("result");

    QTest::newRow("GET") << QByteArray("GET") << QByteArray() << (int)Tf::HttpMethod::Get;
    QTest::newRow("OPTIONS") << QByteArray("OPTIONS") << QByteArray() << (int)Tf::HttpMethod::Options;
    QTest::newRow("QUERY") << QByteArray("QUERY") << QByteArray() << (int)Tf::HttpMethod::Query;
    QTest::newRow("GET _method=query") << QByteArray("GET") << QByteArray("?_method=query") << (int)Tf::HttpMethod::Query;
    QTest::newRow("GET _method=options") << QByteArray("GET") << QByteArray("?_method=options") << (int)Tf::HttpMethod::Options;
    QTest::newRow("GET _method=unknown") << QByteArray("GET") << QByteArray("?_method=unknown") << (int)Tf::HttpMethod::Get;
}


// The token isn't necessary
void TestCsrfProtection::safeMethods()
{
    QFETCH(QByteArray, method);
    QFETCH(QByteArray, query);
    QFETCH(int, result);

    // QUERY must have Content-Type
    auto res = request(method, query, (method == "QUERY") ? "Content-Type: application/json\r\n" : "", "");
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, QByteArray::number(result) + ":");
}


int main(int argc, char *argv[])
{
    // An application root in a temporary directory
    QTemporaryDir root;
    QFile ini(root.filePath("config/application.ini"));
    if (!root.isValid() || !QDir(root.path()).mkpath("config") || !ini.open(QIODevice::WriteOnly)) {
        return 1;
    }
    ini.write("ListenPort=8800\nMultiProcessingModule=thread\nMPM.thread.MaxAppServers=1\nMPM.thread.MaxThreadsPerAppServer=4\n"
              "EnableCsrfProtectionModule=true\nEnableHttpMethodOverride=true\nHttpKeepAliveTimeout=5\n"
              "Session.Name=TFSESSION\nSession.StoreType=file\nSession.GcMaxLifeTime=1800\nSession.CookiePath=/\n"
              "Session.Secret=DqLKxhbDQ34JOLByfPlPjOrOCA9w1K\n");
    ini.close();

    QByteArray path = root.path().toLocal8Bit();
    char *args[] = {argv[0], path.data(), nullptr};
    int count = 2;
    TWebApplication app(count, args);
    Tf::setupSystemLogger(new TStdErrSystemLogger);
    Tf::setupAppLoggers();
    app.setDatabaseEnvironment("test");

    int sd = TApplicationServerBase::nativeListen(QHostAddress::LocalHost, 0);
    sockaddr_in addr {};
    socklen_t len = sizeof(addr);
    if (sd <= 0 || ::getsockname(sd, (sockaddr *)&addr, &len) < 0) {
        return 1;
    }
    serverPort = ntohs(addr.sin_port);

    auto *server = TThreadApplicationServer::instance(sd);
    if (!server->start(false)) {
        return 1;
    }

    TestCsrfProtection test;
    int ret = QTest::qExec(&test, argc, argv);
    server->stop();
    return ret;
}

#include "main.moc"
