#include <QTcpServer>
#include <QTcpSocket>
#include <TOAuth2Client>
#include <TfTest/TfTest>


// Authorization server which redirects any request to the specified location
class AuthServer : public QTcpServer {
    Q_OBJECT
public:
    QByteArray location;
    QByteArrayList targets;  // Request targets received

    AuthServer()
    {
        connect(this, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                if (!socket->peek(65536).contains("\r\n\r\n")) {
                    return;
                }
                targets << socket->readAll().split(' ').value(1);
                socket->write("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                socket->disconnectFromHost();
            });
        });
        listen(QHostAddress::LocalHost);
    }

    QUrl url(const QString &path) const
    {
        return QUrl(QString("http://127.0.0.1:%1%2").arg(serverPort()).arg(path));
    }
};


class TestOAuth2Client : public QObject {
    Q_OBJECT
private slots:
    void returnedUrl_data();
    void returnedUrl();
    void error_data();
    void error();
    void requestedQuery();
};


void TestOAuth2Client::returnedUrl_data()
{
    QTest::addColumn<QByteArray>("query");

    QTest::newRow("plain") << QByteArray("code=abc&state=x");
    QTest::newRow("delimiters") << QByteArray("code=a%26b%2Bc%23d%3De&state=x");
    QTest::newRow("percent") << QByteArray("code=100%2525&state=x");
    QTest::newRow("plus") << QByteArray("scope=read+write&state=x");
    QTest::newRow("nested url") << QByteArray("next=https%3A%2F%2Fapp.example%2Fcb%3Fa%3D1%26b%3D2&state=x");
    QTest::newRow("utf-8") << QByteArray("name=%E5%AF%BF%E5%8F%B8&state=x");
}

// The URL of the Location header must be returned as it is
void TestOAuth2Client::returnedUrl()
{
    QFETCH(QByteArray, query);

    AuthServer server;
    server.location = server.url("/login?").toEncoded() + query;

    TOAuth2Client client("id");
    QUrl url = client.startAuthorization(server.url("/authorize"), {"read"}, "x", QUrl("https://app.example/cb"));

    QCOMPARE(url.toEncoded(), server.location);
    QCOMPARE(client.errorCode(), TOAuth2Client::NoError);
    // The browser follows the redirection, not the client
    QCOMPARE(server.targets.count(), 1);
}


void TestOAuth2Client::error_data()
{
    QTest::addColumn<QByteArray>("query");
    QTest::addColumn<int>("code");

    QTest::newRow("error") << QByteArray("error=access_denied&state=x") << (int)TOAuth2Client::AccessDenied;
    QTest::newRow("description") << QByteArray("error=invalid_scope&error_description=50%25+A%26B") << (int)TOAuth2Client::InvalidScope;
    // A delimiter in a value must not make another parameter
    QTest::newRow("not error") << QByteArray("code=a%26error%3Daccess_denied&state=x") << (int)TOAuth2Client::NoError;
}

void TestOAuth2Client::error()
{
    QFETCH(QByteArray, query);
    QFETCH(int, code);

    AuthServer server;
    server.location = server.url("/cb?").toEncoded() + query;

    TOAuth2Client client("id");
    client.startAuthorization(server.url("/authorize"), {"read"}, "x", QUrl("https://app.example/cb"));
    QCOMPARE((int)client.errorCode(), code);
}


// RFC 6749 4.1.1: the parameters are in application/x-www-form-urlencoded
void TestOAuth2Client::requestedQuery()
{
    AuthServer server;
    server.location = server.url("/login").toEncoded();

    TOAuth2Client client("id&1");
    client.startAuthorization(server.url("/authorize"), {"read", "write"}, "a&b=c+d#e%26",
        QUrl("https://app.example/cb?a=1&b=x%20y%26z"), {{"login_hint", QString::fromUtf8("寿 司&x")}});

    QVERIFY(!server.targets.isEmpty());
    QCOMPARE(server.targets.first(), QByteArray("/authorize?response_type=code&client_id=id%261&scope=read+write"
        "&redirect_uri=https%3A%2F%2Fapp.example%2Fcb%3Fa%3D1%26b%3Dx%2520y%2526z"
        "&state=a%26b%3Dc%2Bd%23e%2526&login_hint=%E5%AF%BF+%E5%8F%B8%26x"));
}

TF_TEST_MAIN(TestOAuth2Client)
#include "main.moc"
