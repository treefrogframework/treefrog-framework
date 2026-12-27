#include <TfTest/TfTest>
#include <THttpRequest>
#include "tforwardedheader.h"

using Type = TForwardedHeader::Type;


class TestForwarded : public QObject {
    Q_OBJECT
private slots:
    void parse_data();
    void parse();
    void nodeAddress_data();
    void nodeAddress();
    void originator_data();
    void originator();
    void typeFromName();
    void trustedProxies();
    void request_data();
    void request();
};


static THttpRequestHeader createHeader(const QByteArrayList &lines)
{
    return THttpRequestHeader("GET / HTTP/1.1\r\nHost: backend\r\n" + lines.join("\r\n") + "\r\n\r\n");
}


// Elements are written as "for|by|host|proto"
void TestForwarded::parse_data()
{
    QTest::addColumn<QByteArrayList>("lines");
    QTest::addColumn<QByteArrayList>("elements");

    using L = QByteArrayList;
    QTest::newRow("no header") << L {} << L {};
    QTest::newRow("empty") << L {"Forwarded:"} << L {};
    // Examples in RFC 7239
    QTest::newRow("rfc1") << L {"Forwarded: for=\"_gazonk\""} << L {"_gazonk|||"};
    QTest::newRow("rfc2") << L {"Forwarded: For=\"[2001:db8:cafe::17]:4711\""} << L {"[2001:db8:cafe::17]:4711|||"};
    QTest::newRow("rfc3") << L {"Forwarded: for=192.0.2.60;proto=http;by=203.0.113.43"} << L {"192.0.2.60|203.0.113.43||http"};
    QTest::newRow("rfc4") << L {"Forwarded: for=192.0.2.43, for=198.51.100.17"} << L {"192.0.2.43|||", "198.51.100.17|||"};
    QTest::newRow("rfc5") << L {"Forwarded: for=192.0.2.43, for=\"[2001:db8:cafe::17]\"", "Forwarded: for=unknown"}
                          << L {"192.0.2.43|||", "[2001:db8:cafe::17]|||", "unknown|||"};
    QTest::newRow("case") << L {"forwarded: FOR=_a;HOST=Example.com;PROTO=HTTPS"} << L {"_a||Example.com|https"};
    QTest::newRow("delimiters in quotes") << L {"Forwarded: for=_a;host=\"a,b;c=\\\"d\\\\\", for=_b"} << L {"_a||a,b;c=\"d\\|", "_b|||"};
    QTest::newRow("spaces") << L {"Forwarded:  for=_a ; proto=http\t,  for=_b "} << L {"_a|||http", "_b|||"};
    QTest::newRow("empty elements") << L {"Forwarded: , for=_a;,;, ,for=_b,"} << L {"_a|||", "_b|||"};
    QTest::newRow("extension") << L {"Forwarded: secret=x;for=_a"} << L {"_a|||"};
    QTest::newRow("no for") << L {"Forwarded: proto=https"} << L {"|||https"};
    QTest::newRow("unquoted port") << L {"Forwarded: for=192.0.2.1:80,for=[::1]:80"} << L {"192.0.2.1:80|||", "[::1]:80|||"};
    // Malformed
    QTest::newRow("not closed") << L {"Forwarded: for=\"_a, for=_b"} << L {"|||"};
    QTest::newRow("escape at the end") << L {"Forwarded: for=\"_a\\"} << L {"|||"};
    QTest::newRow("no value") << L {"Forwarded: for=, for=_b"} << L {"|||"};
    QTest::newRow("no equal") << L {"Forwarded: a, for=_b"} << L {"|||"};
    QTest::newRow("space before equal") << L {"Forwarded: for =a"} << L {"|||"};
    QTest::newRow("duplicate") << L {"Forwarded: for=_a;For=_b"} << L {"|||"};
    QTest::newRow("garbage after quotes") << L {"Forwarded: for=\"_a\"b"} << L {"|||"};
    QTest::newRow("malformed first line") << L {"Forwarded: for=\"_a", "Forwarded: for=_b"} << L {"|||", "_b|||"};
    QTest::newRow("malformed last line") << L {"Forwarded: for=_a", "Forwarded: for=\"_b"} << L {"|||"};
    // Values not allowed as a node; the whole line isn't used
    for (auto node : {"unix:", "unix:/tmp/a", "", "a", "example.com", "_", "_a/b", "_a:_", "192.0.2.256", "127.1", "192.0.2.1:", "192.0.2.1:http",
             "192.0.2.1:123456", "2001:db8::1", "[192.0.2.1]", "[2001:db8::1", "[2001:db8::1]80", "[fe80::1%eth0]", "unknown:x"}) {
        const QByteArray quoted = QByteArray("\"") + node + "\"";
        QTest::newRow(("invalid for=" + quoted).data()) << L {"Forwarded: for=192.0.2.1, for=" + quoted + ";proto=https, for=192.0.2.2"} << L {"|||"};
        QTest::newRow(("invalid by=" + quoted).data()) << L {"Forwarded: for=192.0.2.1;by=" + quoted + ";proto=https"} << L {"|||"};
    }
    QTest::newRow("invalid without quotes") << L {"Forwarded: for=unix:;proto=https"} << L {"|||"};
    QTest::newRow("invalid first line") << L {"Forwarded: for=unix:", "Forwarded: for=192.0.2.1"} << L {"|||", "192.0.2.1|||"};
    for (auto node : {"192.0.2.1", "192.0.2.1:80", "192.0.2.1:_p-1.x", "[2001:db8::1]", "[2001:db8::1]:80", "unknown", "Unknown", "unknown:80", "_a.B-1_", "_a:80"}) {
        QTest::newRow((QByteArray("valid ") + node).data()) << L {QByteArray("Forwarded: for=\"") + node + "\";by=\"" + node + "\""} << L {QByteArray(node) + '|' + node + "||"};
    }
}


void TestForwarded::parse()
{
    QFETCH(QByteArrayList, lines);
    QFETCH(QByteArrayList, elements);

    QByteArrayList actual;
    const TForwardedHeader forwarded(Type::Forwarded, createHeader(lines));
    for (auto &e : forwarded.elements()) {
        actual << e.forNode + '|' + e.byNode + '|' + e.host + '|' + e.proto;
    }
    QCOMPARE(actual, elements);
}


void TestForwarded::nodeAddress_data()
{
    QTest::addColumn<QByteArray>("node");
    QTest::addColumn<QString>("address");  // empty if invalid

    auto add = [](const char *node, const char *address) {
        QTest::newRow(*node ? node : "(empty)") << QByteArray(node) << QString(address);
    };
    add("192.0.2.1", "192.0.2.1");
    add("192.0.2.1:8080", "192.0.2.1");
    add("192.0.2.1:_port", "192.0.2.1");
    add("[2001:db8::1]", "2001:db8::1");
    add("[2001:db8::1]:8080", "2001:db8::1");
    add("2001:db8::1", "2001:db8::1");
    add("[::ffff:192.0.2.1]", "192.0.2.1");
    add("", "");
    add("unknown", "");
    add("_hidden", "");
    add("127.1", "");
    add("192.0.2.256", "");
    add("192.0.2.1:", "");
    add("192.0.2.1:http", "");
    add("192.0.2.1:123456", "");
    add("[192.0.2.1]", "");
    add("[2001:db8::1", "");
    add("[2001:db8::1]8080", "");
    add("[fe80::1%eth0]", "");
}


void TestForwarded::nodeAddress()
{
    QFETCH(QByteArray, node);
    QFETCH(QString, address);
    const QHostAddress actual = TForwardedHeader::nodeAddress(node);
    QCOMPARE(actual.isNull(), address.isEmpty());
    QCOMPARE(actual.toString(), address);
}


// Trusted proxies: 10.0.0.1, 10.0.0.2 and 2001:db8::1
void TestForwarded::originator_data()
{
    QTest::addColumn<bool>("rfc7239");
    QTest::addColumn<QByteArrayList>("lines");
    QTest::addColumn<QString>("result");  // address|host|proto

    using L = QByteArrayList;
    QTest::newRow("no header") << true << L {} << "||";
    QTest::newRow("one") << true << L {"Forwarded: for=192.0.2.1;host=a.com;proto=https"} << "192.0.2.1|a.com|https";
    QTest::newRow("spoofed") << true << L {"Forwarded: for=1.1.1.1;host=evil;proto=x, for=192.0.2.1;proto=https"} << "192.0.2.1||https";
    QTest::newRow("spoofed line") << true << L {"Forwarded: for=1.1.1.1", "Forwarded: for=192.0.2.1"} << "192.0.2.1||";
    QTest::newRow("spoofed malformed line") << true << L {"Forwarded: for=\"", "Forwarded: for=192.0.2.1"} << "192.0.2.1||";
    QTest::newRow("two proxies") << true << L {"Forwarded: for=192.0.2.1;proto=https, for=10.0.0.2;proto=http"} << "192.0.2.1||https";
    QTest::newRow("IPv6 proxy") << true << L {"Forwarded: for=192.0.2.1, for=\"[2001:0DB8:0::1]:80\""} << "192.0.2.1||";
    QTest::newRow("mapped proxy") << true << L {"Forwarded: for=192.0.2.1, for=\"[::ffff:10.0.0.2]\""} << "192.0.2.1||";
    QTest::newRow("unknown") << true << L {"Forwarded: for=1.1.1.1, for=unknown;proto=https"} << "||https";
    QTest::newRow("invalid node") << true << L {"Forwarded: for=192.0.2.1;host=a.com, for=\"unix:\";proto=https"} << "||";
    QTest::newRow("all trusted") << true << L {"Forwarded: for=10.0.0.1, for=10.0.0.2"} << "||";
    QTest::newRow("other header") << true << L {"X-Forwarded-For: 192.0.2.1"} << "||";

    QTest::newRow("xff one") << false << L {"X-Forwarded-For: 192.0.2.1"} << "192.0.2.1||";
    QTest::newRow("xff spoofed") << false << L {"X-Forwarded-For: 1.1.1.1, 192.0.2.1,10.0.0.2"} << "192.0.2.1||";
    QTest::newRow("xff spoofed line") << false << L {"X-Forwarded-For: 1.1.1.1", "X-Forwarded-For: 192.0.2.1"} << "192.0.2.1||";
    QTest::newRow("xff port") << false << L {"X-Forwarded-For: 192.0.2.1:4711"} << "192.0.2.1||";
    QTest::newRow("xff IPv6") << false << L {"X-Forwarded-For: 2001:db8::2, 2001:db8::1"} << "2001:db8::2||";
    QTest::newRow("xff unknown") << false << L {"X-Forwarded-For: 1.1.1.1, unknown"} << "||";
    QTest::newRow("xff invalid") << false << L {"X-Forwarded-For: 192.0.2.1, unix:"} << "||";
    QTest::newRow("xff invalid before the client") << false << L {"X-Forwarded-For: unix:, 192.0.2.1"} << "192.0.2.1||";
    QTest::newRow("xff empty") << false << L {"X-Forwarded-For: , "} << "||";
    QTest::newRow("xff other header") << false << L {"Forwarded: for=1.1.1.1", "X-Forwarded-For: 192.0.2.1"} << "192.0.2.1||";
}


void TestForwarded::originator()
{
    QFETCH(bool, rfc7239);
    QFETCH(QByteArrayList, lines);
    QFETCH(QString, result);

    const auto proxies = TForwardedHeader::TrustedProxies::fromStringList({"10.0.0.1", "10.0.0.2 2001:db8::1"});
    const TForwardedHeader forwarded(rfc7239 ? Type::Forwarded : Type::XForwardedFor, createHeader(lines));
    const auto org = forwarded.originator(proxies);
    QCOMPARE(org.address.toString() + '|' + org.host + '|' + org.proto, result);
}


void TestForwarded::typeFromName()
{
    QVERIFY(TForwardedHeader::typeFromName("Forwarded") == Type::Forwarded);
    QVERIFY(TForwardedHeader::typeFromName("forwarded") == Type::Forwarded);
    QVERIFY(TForwardedHeader::typeFromName("FORWARDED") == Type::Forwarded);
    QVERIFY(TForwardedHeader::typeFromName("X-Forwarded-For") == Type::XForwardedFor);
    QVERIFY(TForwardedHeader::typeFromName(" x-forwarded-for ") == Type::XForwardedFor);
    QVERIFY(TForwardedHeader::typeFromName("") == Type::None);
    QVERIFY(TForwardedHeader::typeFromName("X-Real-IP") == Type::None);
}


void TestForwarded::trustedProxies()
{
    auto proxies = TForwardedHeader::TrustedProxies::fromStringList({"127.0.0.1,::1", "invalid", ""});
    QCOMPARE(proxies.addresses.count(), 2);
    QVERIFY(proxies.contains(QHostAddress("127.0.0.1")));
    QVERIFY(proxies.contains(QHostAddress("::ffff:127.0.0.1")));
    QVERIFY(proxies.contains(QHostAddress("::1")));
    QVERIFY(!proxies.contains(QHostAddress("127.0.0.2")));
    QVERIFY(!proxies.contains(QHostAddress()));

    proxies = TForwardedHeader::TrustedProxies::fromStringList({"unix:"});
    QVERIFY(proxies.addresses.isEmpty());
}


// By the settings in config/application.ini
void TestForwarded::request_data()
{
    QTest::addColumn<QString>("peer");
    QTest::addColumn<QByteArrayList>("lines");
    QTest::addColumn<QString>("result");

    using L = QByteArrayList;
    const L lines {"Forwarded: for=192.0.2.1;host=a.com;proto=https, for=10.0.0.1"};
    QTest::newRow("trusted") << "127.0.0.1" << lines << "192.0.2.1|a.com|https";
    QTest::newRow("mapped") << "::ffff:127.0.0.1" << lines << "192.0.2.1|a.com|https";
    QTest::newRow("not trusted") << "192.0.2.9" << lines << "192.0.2.9|backend|";
    QTest::newRow("no address") << "" << lines << "|backend|";
    QTest::newRow("no header") << "127.0.0.1" << L {} << "127.0.0.1|backend|";
    QTest::newRow("unknown") << "127.0.0.1" << L {"Forwarded: for=unknown"} << "127.0.0.1|backend|";
    QTest::newRow("X-Forwarded-For") << "127.0.0.1" << L {"X-Forwarded-For: 192.0.2.1"} << "127.0.0.1|backend|";
}


void TestForwarded::request()
{
    QFETCH(QString, peer);
    QFETCH(QByteArrayList, lines);
    QFETCH(QString, result);

    const THttpRequest req(createHeader(lines), QByteArray(), QHostAddress(peer), nullptr);
    QCOMPARE(req.originatingClientAddress().toString() + '|' + req.originatingHost() + '|' + req.originatingScheme(), result);
}


TF_TEST_MAIN(TestForwarded)
#include "main.moc"
