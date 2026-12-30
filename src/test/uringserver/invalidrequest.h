#pragma once
//
// Requests whose end of the body is ambiguous, common to the tests of the servers. If they
// are accepted, a part of the body could be handled as a next request (request smuggling).
//
#include <QByteArray>
#include <QtTest/QtTest>


// Adds the rows of the columns, request (QByteArray) and status (int)
inline void addAmbiguousRequests()
{
    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\n";
    const QByteArray chunk = "1c\r\nGET /test/echo HTTP/1.1\r\n\r\n\r\n0\r\n\r\n";

    QTest::newRow("chunked") << post + "Transfer-Encoding: chunked\r\n\r\n" + chunk << 501;
    QTest::newRow("chunked, lower case") << post + "transfer-encoding:chunked\r\n\r\n" + chunk << 501;
    QTest::newRow("chunked, space before colon") << post + "Transfer-Encoding : chunked\r\n\r\n" + chunk << 501;
    QTest::newRow("chunked and length") << post + "Content-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n" + chunk << 501;
    QTest::newRow("chunked after a line without colon") << post + "abc\r\nTransfer-Encoding: chunked\r\n\r\n" + chunk << 400;
    QTest::newRow("empty length") << post + "Content-Length:\r\n\r\na" << 400;
    QTest::newRow("negative length") << post + "Content-Length: -1\r\n\r\n" << 400;
    QTest::newRow("signed length") << post + "Content-Length: +1\r\n\r\na" << 400;
    QTest::newRow("not number") << post + "Content-Length: 1x\r\n\r\na" << 400;
    QTest::newRow("list of lengths") << post + "Content-Length: 1, 1\r\n\r\na" << 400;
    QTest::newRow("overflow") << post + "Content-Length: 18446744073709551617\r\n\r\na" << 400;
    QTest::newRow("duplicate length") << post + "Content-Length: 1\r\ncontent-length: 2\r\n\r\nab" << 400;
    QTest::newRow("same length twice") << post + "Content-Length: 1\r\nContent-Length: 1\r\n\r\na" << 400;
    QTest::newRow("length after a line without colon") << post + "abc\r\nContent-Length: 1\r\n\r\na" << 400;
    QTest::newRow("no request line") << QByteArray("abc\r\n\r\n") << 400;
}
