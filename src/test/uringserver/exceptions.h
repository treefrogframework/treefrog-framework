#pragma once
//
// Exceptions thrown by actions, common to the tests of the servers. /test/exception?s=(type) throws
// an exception of the type.
//
#include "client.h"
#include <QFile>
#include <QtTest/QtTest>
#include <TfException>
#include <stdexcept>


inline void throwException(const QByteArray &type)
{
    if (type.endsWith("runtime")) {
        throw RuntimeException("secret message", __FILE__, __LINE__);
    } else if (type.endsWith("std")) {
        throw std::runtime_error("secret message");
    } else if (type.endsWith("security")) {
        throw SecurityException("secret message", __FILE__, __LINE__);
    } else if (type.endsWith("client")) {
        throw ClientErrorException(409, __FILE__, __LINE__);
    } else if (type.endsWith("int")) {
        throw 1;
    }
}


// Returns the lines of the access log that contain the string
inline QByteArrayList accessLogLines(const QByteArray &str)
{
    QByteArrayList lines;
    QFile file("log/access.log");
    if (file.open(QIODevice::ReadOnly)) {
        for (auto &line : file.readAll().split('\n')) {
            if (line.contains(str)) {
                lines << line;
            }
        }
    }
    return lines;
}


inline void addExceptions()
{
    QTest::addColumn<QByteArray>("type");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<bool>("closed");

    const QByteArray error = "<html><body>Internal Server Error (500)</body></html>";
    QTest::newRow("RuntimeException") << QByteArray("runtime") << 500 << error << true;
    QTest::newRow("std::exception") << QByteArray("std") << 500 << error << true;
    QTest::newRow("not std::exception") << QByteArray("int") << 500 << error << true;
    QTest::newRow("SecurityException") << QByteArray("security") << 403 << QByteArray("<html><body>Forbidden (403)</body></html>") << false;
    QTest::newRow("ClientErrorException") << QByteArray("client") << 409 << QByteArray("<html><body>Conflict (409)</body></html>") << false;

    // The response that hasn't been sent yet is discarded
    QTest::newRow("rendered, RuntimeException") << QByteArray("rendered-runtime") << 500 << error << true;
    QTest::newRow("rendered, std::exception") << QByteArray("rendered-std") << 500 << error << true;
    QTest::newRow("rendered, not std::exception") << QByteArray("rendered-int") << 500 << error << true;
    QTest::newRow("rendered, SecurityException") << QByteArray("rendered-security") << 403 << QByteArray("<html><body>Forbidden (403)</body></html>") << false;

    // The response has been sent already
    QTest::newRow("flushed, RuntimeException") << QByteArray("flushed-runtime") << 200 << QByteArray("rendered") << true;
    QTest::newRow("flushed, std::exception") << QByteArray("flushed-std") << 200 << QByteArray("rendered") << true;
    QTest::newRow("flushed, not std::exception") << QByteArray("flushed-int") << 200 << QByteArray("rendered") << true;
    QTest::newRow("flushed, SecurityException") << QByteArray("flushed-security") << 200 << QByteArray("rendered") << true;
    QTest::newRow("flushed, ClientErrorException") << QByteArray("flushed-client") << 200 << QByteArray("rendered") << true;
    QTest::newRow("flushed, no exception") << QByteArray("flushed-none") << 200 << QByteArray("rendered") << true;

    // In postFilter(), which is called before the response is sent
    QTest::newRow("postFilter") << QByteArray("filter-runtime") << 500 << error << true;
    QTest::newRow("postFilter in flushResponse()") << QByteArray("flushed-filter-runtime") << 500 << error << true;
}


inline void checkException()
{
    QFETCH(QByteArray, type);
    QFETCH(int, status);
    QFETCH(QByteArray, body);
    QFETCH(bool, closed);

    const QByteArray path = "/test/exception?s=" + type;
    const auto before = accessLogLines(path + " ").count();

    Client client;
    auto res = client.get(path);
    QCOMPARE(res.status, status);
    QCOMPARE(res.body, body);
    QVERIFY2(res.header.contains(closed ? "\r\nConnection: close\r\n" : "\r\nConnection: Keep-Alive\r\n"), res.header.data());
    if (closed) {
        QVERIFY(client.isClosed());  // without a second response
    } else {
        QCOMPARE(client.get("/test/echo?s=a").body, "[a]");
    }

    // The server is still running
    QCOMPARE(Client().get("/test/echo?s=b").body, "[b]");

    // Only one line in the access log. Waits a little more, for a second one
    QTRY_VERIFY(accessLogLines(path + " ").count() > before);
    Tf::msleep(200);
    const auto lines = accessLogLines(path + " ");
    QCOMPARE(lines.count(), before + 1);
    const auto bytes = QByteArray::number(res.header.size() + 2 + res.body.size());
    QVERIFY2(lines.last().endsWith(" " + QByteArray::number(status) + " " + bytes), lines.last().data());
}
