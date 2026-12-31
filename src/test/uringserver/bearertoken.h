#pragma once
//
// Authentication with a Bearer token (RFC 6750), common to the tests of the servers. /test/bearer
// returns 200 if the token is "valid", otherwise calls renderUnauthorized().
//
#include "client.h"
#include <QtTest/QtTest>


inline void addBearerTokens()
{
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("challenge");

    const QByteArray invalid = "Bearer realm=\"api\", error=\"invalid_token\"";
    QTest::newRow("valid") << QByteArray("Authorization: Bearer valid\r\n") << 200 << QByteArray();
    QTest::newRow("no header") << QByteArray() << 401 << QByteArray("Bearer realm=\"api\"");  // without an error code
    QTest::newRow("Basic") << QByteArray("Authorization: Basic dmFsaWQ=\r\n") << 401 << QByteArray("Bearer realm=\"api\"");
    QTest::newRow("wrong token") << QByteArray("Authorization: Bearer abc\r\n") << 401 << invalid;
    QTest::newRow("malformed") << QByteArray("Authorization: bearer valid,valid\r\n") << 401 << invalid;
    QTest::newRow("no token") << QByteArray("Authorization: Bearer\r\n") << 401 << invalid;
    QTest::newRow("two fields") << QByteArray("Authorization: Bearer valid\r\nAuthorization: Bearer valid\r\n") << 401 << invalid;
}


inline void checkBearerToken()
{
    QFETCH(QByteArray, header);
    QFETCH(int, status);
    QFETCH(QByteArray, challenge);

    for (bool json : {true, false}) {
        Client client;
        auto res = client.get("/test/bearer", header + (json ? "Accept: application/json\r\n" : ""));
        QCOMPARE(res.status, status);
        QCOMPARE(res.header.contains("\r\nWWW-Authenticate: "), !challenge.isEmpty());
        QVERIFY2(challenge.isEmpty() || res.header.contains("\r\nWWW-Authenticate: " + challenge + "\r\n"), res.header.data());
        QCOMPARE(res.header.contains("\r\nContent-Type: application/problem+json\r\n"), json && status == 401);
        QCOMPARE(client.get("/test/echo?s=a").body, "[a]");  // The connection can be used again
    }

    // Characters that can't be in the header
    Client client;
    auto res = client.get("/test/bearer?realm=a%22b%5Cc%0D%0AX-Injected:1");
    QCOMPARE(res.status, 401);
    QVERIFY2(res.header.contains("\r\nWWW-Authenticate: Bearer realm=\"a\\\"b\\\\cX-Injected:1\"\r\n"), res.header.data());
}
