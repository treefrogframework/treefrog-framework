#pragma once
//
// Requests of each HTTP method, common to the tests of the servers. The routes are in config/routes.cfg
// and /test/echo?s=a returns "[a]".
//
#include "client.h"
#include <QtTest/QtTest>


// length is Content-Length, or -1 if there must be no such header
inline void addMethods()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("allow");
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<int>("length");

    const QByteArray items = "/api/items?s=a";
    const QByteArray allow = "GET, HEAD, POST, QUERY, OPTIONS";
    QTest::newRow("GET") << QByteArray("GET") << items << 200 << QByteArray() << QByteArray("[a]") << 3;
    QTest::newRow("QUERY without Content-Type") << QByteArray("QUERY") << items << 400 << QByteArray() << QByteArray("<html><body>Bad Request (400)</body></html>") << 43;
    QTest::newRow("QUERY, empty Content-Type") << QByteArray("QUERY") << items + " HTTP/1.1\r\nContent-Type: \r\nX:" << 400 << QByteArray() << QByteArray("<html><body>Bad Request (400)</body></html>") << 43;
    QTest::newRow("QUERY") << QByteArray("QUERY") << items + " HTTP/1.1\r\ncontent-type: application/json\r\nX:" << 200 << QByteArray() << QByteArray("[a]") << 3;
    QTest::newRow("HEAD of the route of GET") << QByteArray("HEAD") << items << 200 << QByteArray() << QByteArray() << 3;
    QTest::newRow("DELETE") << QByteArray("DELETE") << items << 405 << allow << QByteArray("<html><body>Method Not Allowed (405)</body></html>") << 50;
    QTest::newRow("unknown method") << QByteArray("FOO") << items << 405 << allow << QByteArray("<html><body>Method Not Allowed (405)</body></html>") << 50;
    QTest::newRow("OPTIONS") << QByteArray("OPTIONS") << items << 204 << allow << QByteArray() << -1;

    QTest::newRow("GET, no route of GET") << QByteArray("GET") << QByteArray("/api/custom") << 405 << QByteArray("OPTIONS, HEAD") << QByteArray("<html><body>Method Not Allowed (405)</body></html>") << 50;
    QTest::newRow("route of OPTIONS") << QByteArray("OPTIONS") << QByteArray("/api/custom?s=b") << 200 << QByteArray() << QByteArray("[b]") << 3;
    QTest::newRow("route of HEAD") << QByteArray("HEAD") << QByteArray("/api/custom?s=bc") << 200 << QByteArray() << QByteArray() << 4;

    // The default routing and the static files are still available
    QTest::newRow("default routing") << QByteArray("GET") << QByteArray("/test/echo?s=a") << 200 << QByteArray() << QByteArray("[a]") << 3;
    QTest::newRow("HEAD, default routing") << QByteArray("HEAD") << QByteArray("/test/echo?s=a") << 200 << QByteArray() << QByteArray() << 3;
    QTest::newRow("DELETE, default routing") << QByteArray("DELETE") << QByteArray("/test/echo?s=a") << 200 << QByteArray() << QByteArray("[a]") << 3;
    QTest::newRow("no action") << QByteArray("GET") << QByteArray("/test/noaction") << 405 << QByteArray("POST, OPTIONS") << QByteArray("<html><body>Method Not Allowed (405)</body></html>") << 50;
    QTest::newRow("argument, plus") << QByteArray("GET") << QByteArray("/test/param/a+b") << 200 << QByteArray() << QByteArray("[a+b]") << 5;
    QTest::newRow("argument, encoded plus") << QByteArray("GET") << QByteArray("/test/param/a%2Bb") << 200 << QByteArray() << QByteArray("[a+b]") << 5;
    QTest::newRow("argument, space") << QByteArray("GET") << QByteArray("/test/param/a%20b") << 200 << QByteArray() << QByteArray("[a b]") << 5;
    QTest::newRow("argument, encoded slash") << QByteArray("GET") << QByteArray("/test/param/a%2fb%2F") << 200 << QByteArray() << QByteArray("[a/b/]") << 6;
    QTest::newRow("argument, encoded question") << QByteArray("GET") << QByteArray("/test/param/a%3Fb%23") << 200 << QByteArray() << QByteArray("[a?b#]") << 6;
    QTest::newRow("argument, encoded percent") << QByteArray("GET") << QByteArray("/test/param/a%252Fb") << 200 << QByteArray() << QByteArray("[a%2Fb]") << 7;
    QTest::newRow("argument, UTF-8") << QByteArray("GET") << QByteArray("/test/param/%E5%AF%BF") << 200 << QByteArray() << QByteArray("[\xE5\xAF\xBF]") << 5;
    QTest::newRow("encoded slash before the action") << QByteArray("GET") << QByteArray("/test%2Fparam/a") << 404 << QByteArray() << QByteArray("<html><body>Not Found (404)</body></html>") << 41;
    QTest::newRow("outside of public") << QByteArray("GET") << QByteArray("/..%2Fconfig%2Froutes.cfg") << 404 << QByteArray() << QByteArray("<html><body>Not Found (404)</body></html>") << 41;
    QTest::newRow("static file") << QByteArray("GET") << QByteArray("/f1.bin") << 200 << QByteArray() << QByteArray(1, '\0') << 1;
    QTest::newRow("HEAD of a static file") << QByteArray("HEAD") << QByteArray("/f1.bin") << 200 << QByteArray() << QByteArray() << 1;
    QTest::newRow("HEAD of a large file") << QByteArray("HEAD") << QByteArray("/f1048577.bin") << 200 << QByteArray() << QByteArray() << 1048577;
    QTest::newRow("HEAD, not found") << QByteArray("HEAD") << QByteArray("/notfound") << 404 << QByteArray() << QByteArray() << 41;
    QTest::newRow("GET, not found") << QByteArray("GET") << QByteArray("/notfound") << 404 << QByteArray() << QByteArray("<html><body>Not Found (404)</body></html>") << 41;
    QTest::newRow("body of 204") << QByteArray("GET") << QByteArray("/test/nocontent") << 204 << QByteArray() << QByteArray() << -1;
}


inline void checkMethod()
{
    QFETCH(QByteArray, method);
    QFETCH(QByteArray, path);
    QFETCH(int, status);
    QFETCH(QByteArray, allow);
    QFETCH(QByteArray, body);
    QFETCH(int, length);

    Client client;
    for (int i = 0; i < 3; i++) {  // The connection must be able to be used again
        client.send(method + " " + path + " HTTP/1.1\r\nHost: x\r\n\r\n");
        auto res = client.receive(0, method != "HEAD");
        QCOMPARE(res.status, status);
        QCOMPARE(res.body, body);
        QCOMPARE(res.header.contains("\r\nAllow: "), !allow.isEmpty());
        QVERIFY2(allow.isEmpty() || res.header.contains("\r\nAllow: " + allow + "\r\n"), res.header.data());
        QCOMPARE(res.header.contains("\r\nContent-Length: "), length >= 0);
        QVERIFY2(length < 0 || res.header.contains("\r\nContent-Length: " + QByteArray::number(length) + "\r\n"), res.header.data());
    }
}
