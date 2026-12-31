#pragma once
//
// Errors in JSON (RFC 9457) and HTML, selected by the Accept header. Common to the tests of the
// servers. /test/forbidden calls renderErrorResponse(), and /test/problem
// passes the JSON of the request to renderProblemDetails().
//
#include "client.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest/QtTest>


inline void addAcceptHeaders()
{
    QTest::addColumn<QByteArray>("accept");
    QTest::addColumn<bool>("json");

    QTest::newRow("no Accept") << QByteArray() << false;
    QTest::newRow("empty") << QByteArray("Accept: \r\n") << false;
    QTest::newRow("curl") << QByteArray("Accept: */*\r\n") << false;
    QTest::newRow("browser") << QByteArray("Accept: text/html,application/xhtml+xml,application/xml;q=0.9,image/webp,*/*;q=0.8\r\n") << false;
    QTest::newRow("application/*") << QByteArray("Accept: application/*\r\n") << false;
    QTest::newRow("text") << QByteArray("Accept: text/plain\r\n") << false;
    QTest::newRow("json") << QByteArray("Accept: application/json\r\n") << true;
    QTest::newRow("problem+json") << QByteArray("accept: application/problem+json\r\n") << true;
    QTest::newRow("+json") << QByteArray("Accept: application/vnd.api+json\r\n") << true;
    QTest::newRow("upper case, charset") << QByteArray("Accept: Application/JSON; charset=utf-8\r\n") << true;
    QTest::newRow("axios") << QByteArray("Accept: application/json, text/plain, */*\r\n") << true;
    QTest::newRow("jQuery") << QByteArray("Accept: application/json, text/javascript, */*; q=0.01\r\n") << true;
    QTest::newRow("json preferred") << QByteArray("Accept: text/html;q=0.5, application/json\r\n") << true;
    QTest::newRow("html preferred") << QByteArray("Accept: application/json; q=0.5, text/html\r\n") << false;
    QTest::newRow("html preferred by text/*") << QByteArray("Accept: application/json;q=0.5, text/*;q=0.8\r\n") << false;
    QTest::newRow("html less than */*") << QByteArray("Accept: text/html;q=0.1, application/json;Q=0.5, */*\r\n") << true;
    QTest::newRow("json refused") << QByteArray("Accept: application/json;q=0\r\n") << false;
    QTest::newRow("invalid q") << QByteArray("Accept: application/json;q=abc\r\n") << false;
    QTest::newRow("two fields") << QByteArray("Accept: text/plain\r\nAccept: application/json\r\n") << true;
    QTest::newRow("broken") << QByteArray("Accept: ,;,=;q=, json, application/jsonx\r\n") << false;
}


inline void checkAccept()
{
    QFETCH(QByteArray, accept);
    QFETCH(bool, json);

    Client client;
    auto res = client.get("/notfound", accept);
    QCOMPARE(res.status, 404);
    QVERIFY2(res.header.contains(json ? "\r\nContent-Type: application/problem+json\r\n" : "\r\nContent-Type: text/html\r\n"), res.header.data());
    QVERIFY(res.header.contains("\r\nVary: Accept\r\n"));
    QCOMPARE(QJsonDocument::fromJson(res.body).isObject(), json);

    // The other responses aren't affected
    res = client.get("/test/echo?s=a", accept);
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, "[a]");
    QVERIFY(!res.header.contains("\r\nVary: "));
}


inline void addProblems()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("title");

    QTest::newRow("not found") << QByteArray("GET") << QByteArray("/notfound") << 404 << QByteArray("Not Found");
    QTest::newRow("no action") << QByteArray("GET") << QByteArray("/test/none") << 404 << QByteArray("Not Found");
    QTest::newRow("method not allowed") << QByteArray("DELETE") << QByteArray("/api/items") << 405 << QByteArray("Method Not Allowed");
    QTest::newRow("QUERY without Content-Type") << QByteArray("QUERY") << QByteArray("/api/items") << 400 << QByteArray("Bad Request");
    QTest::newRow("renderErrorResponse()") << QByteArray("GET") << QByteArray("/test/forbidden") << 403 << QByteArray("Forbidden");
    QTest::newRow("RuntimeException") << QByteArray("GET") << QByteArray("/test/exception?s=runtime") << 500 << QByteArray("Internal Server Error");
    QTest::newRow("SecurityException") << QByteArray("GET") << QByteArray("/test/exception?s=security") << 403 << QByteArray("Forbidden");
    QTest::newRow("ClientErrorException") << QByteArray("GET") << QByteArray("/test/exception?s=client") << 409 << QByteArray("Conflict");
    QTest::newRow("rendered, std::exception") << QByteArray("GET") << QByteArray("/test/exception?s=rendered-std") << 500 << QByteArray("Internal Server Error");
}


inline void checkProblem()
{
    QFETCH(QByteArray, method);
    QFETCH(QByteArray, path);
    QFETCH(int, status);
    QFETCH(QByteArray, title);

    for (bool json : {true, false}) {
        Client client;
        client.send(method + " " + path + " HTTP/1.1\r\nHost: x\r\n" + (json ? "Accept: application/json\r\n" : "") + "\r\n");
        auto res = client.receive();
        QCOMPARE(res.status, status);
        QCOMPARE(res.header.contains("\r\nContent-Type: application/problem+json\r\n"), json);
        QCOMPARE(res.header.count("\r\nVary: Accept\r\n"), 1);
        QCOMPARE(res.header.contains("\r\nAllow: "), status == 405);
        if (json) {
            const QJsonObject problem {{"type", "about:blank"}, {"title", QString(title)}, {"status", status}};
            QCOMPARE(QJsonDocument::fromJson(res.body).object(), problem);
        }
    }

    // The same header without the body
    if (method == "GET") {
        Client client;
        client.send("HEAD " + path + " HTTP/1.1\r\nHost: x\r\nAccept: application/json\r\nConnection: close\r\n\r\n");
        auto res = client.receive(0, false);
        QCOMPARE(res.status, status);
        QVERIFY(res.header.contains("\r\nContent-Type: application/problem+json\r\n"));
        QVERIFY(client.isClosed());
    }
}


inline void addRenderProblems()
{
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<QByteArray>("problem");
    QTest::addColumn<int>("status");
    QTest::addColumn<bool>("result");

    const QByteArray problem = R"({"detail":"Invalid values","errors":[{"detail":"Required","pointer":"#/title"}],"status":422,"title":"Unprocessable Content"})";
    QTest::newRow("status") << QByteArray() << problem << 422 << true;
    QTest::newRow("status set before") << QByteArray("s=400") << problem << 422 << true;
    QTest::newRow("no status") << QByteArray("s=409") << QByteArray(R"({"title":"Conflict"})") << 409 << true;
    QTest::newRow("not an error") << QByteArray("s=409") << QByteArray(R"({"status":200})") << 409 << true;
    QTest::newRow("not a number") << QByteArray("s=409") << QByteArray(R"({"status":"422"})") << 409 << true;
    QTest::newRow("rendered already") << QByteArray("rendered=1") << problem << 200 << false;
}


// The format doesn't depend on the Accept header
inline void checkRenderProblem()
{
    QFETCH(QByteArray, query);
    QFETCH(QByteArray, problem);
    QFETCH(int, status);
    QFETCH(bool, result);

    Client client;
    client.send("POST /test/problem?" + query + " HTTP/1.1\r\nHost: x\r\nAccept: text/html\r\nContent-Type: application/json\r\nContent-Length: "
        + QByteArray::number(problem.size()) + "\r\n\r\n" + problem);
    auto res = client.receive();
    QCOMPARE(res.status, status);
    QVERIFY(res.header.contains(result ? "\r\nX-Result: true\r\n" : "\r\nX-Result: false\r\n"));
    QCOMPARE(res.header.contains("\r\nContent-Type: application/problem+json\r\n"), result);
    QCOMPARE(res.body, result ? problem : QByteArray("rendered"));
}
