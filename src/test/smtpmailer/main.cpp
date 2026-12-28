#include <TfTest/TfTest>
#include "tsmtpmailer.h"
#include "tsendmailmailer.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>


// SMTP server that receives one connection
class SmtpServer : public QThread
{
public:
    SmtpServer()
    {
        start();
        _ready.acquire();
    }
    ~SmtpServer() { wait(); }

    uint16_t port {0};
    QByteArrayList commands;  // Read these after wait()
    QByteArray data;  // as received
    QByteArray message;  // decoded

protected:
    void run() override
    {
        QTcpServer server;
        server.listen(QHostAddress::LocalHost);
        port = server.serverPort();
        _ready.release();

        if (!server.waitForNewConnection(5000)) {
            return;
        }
        QTcpSocket *socket = server.nextPendingConnection();
        auto reply = [&](const QByteArray &line) {
            socket->write(line + "\r\n");
            socket->waitForBytesWritten(5000);
        };

        bool receiving = false;
        reply("220 ready");
        for (;;) {
            while (!socket->canReadLine()) {
                if (!socket->waitForReadyRead(5000)) {
                    return;
                }
            }
            QByteArray line = socket->readLine();
            if (receiving) {
                if (line == ".\r\n") {
                    receiving = false;
                    reply("250 OK");
                } else {
                    data += line;
                    message += line.startsWith('.') ? line.mid(1) : line;
                }
                continue;
            }

            const QByteArray command = line.trimmed().split(' ').value(0);
            commands << command;
            if (command == "DATA") {
                receiving = true;
                reply("354 go ahead");
            } else if (command == "QUIT") {
                reply("221 bye");
                socket->disconnectFromHost();
                return;
            } else {
                reply("250 OK");
            }
        }
    }

private:
    QSemaphore _ready;
};


class TestSmtpMailer : public QObject
{
    Q_OBJECT
private slots:
    void sendMail();
    void sendMailTls();
    void leadingDot_data();
    void leadingDot();
    void bareLineBreak();
#ifdef Q_OS_UNIX
    void sendmailLeadingDot_data();
    void sendmailLeadingDot();
#endif

private:
    static TMailMessage createMessage(const QString &body);
};


TMailMessage TestSmtpMailer::createMessage(const QString &body)
{
    TMailMessage message;
    message.setSubject("test");
    message.setFrom("from@example.com");
    message.addTo("to@example.com");
    message.setBody(body);
    return message;
}


void TestSmtpMailer::sendMail()
{
    QString msg = QString::fromUtf8(
        "From: aoyama <a.kazuharu@gmail.com>\n"       \
        "To: kazu <a.kazuharu@gmail.com>\n"           \
        "Subject: ようこそ!!!\n"                      \
        "\n"                                          \
        "Hello.\nGoodbye.\nこんにちは。\nさようなら。");
    TSmtpMailer mailer("smtp.example.com", 25);
    mailer.setAuthenticationEnabled(true);
    mailer.setUserName("a.kazuharu@gmail.com");
    mailer.setPassword("");
#if 0
    bool res = mailer.send(TMailMessage(msg));
#else
    bool res = 1;  // not test now
#endif
    QVERIFY(res);
}


void TestSmtpMailer::sendMailTls()
{
    QString msg = QString::fromUtf8(
        "From: aoyama <a.kazuharu@gmail.com>\n"       \
        "To: kazu <a.kazuharu@gmail.com>\n"           \
        "Subject: ようこそ!!! with STARTTLS\n"        \
        "\n"                                          \
        "Hello.\nGoodbye.\nこんにちは。\nさようなら。");

    TSmtpMailer mailer("smtp.example.com", 587);
    mailer.setAuthenticationEnabled(true);
    mailer.setTlsRequired(true);
    mailer.setUserName("a.kazuharu@gmail.com");
    mailer.setPassword("");
#if 0
    bool res = mailer.send(TMailMessage(msg));
#else
    bool res = 1;  // not test now
#endif
    QVERIFY(res);
}


void TestSmtpMailer::leadingDot_data()
{
    QTest::addColumn<QString>("body");

    QTest::newRow("no dot") << "Hello.\nGoodbye.";
    QTest::newRow("first line") << ".Hello\nGoodbye.";
    QTest::newRow("middle line") << "Hello\n.hidden\nGoodbye.";
    QTest::newRow("two dots") << "Hello\n..\nGoodbye.";
    QTest::newRow("only dot") << "Hello\n.\nGoodbye.";
    QTest::newRow("only dot, last") << "Hello\n.";
    QTest::newRow("only dot, whole") << ".";
    QTest::newRow("commands") << "Hello\n.\nMAIL FROM:<x@example.com>\nRCPT TO:<y@example.com>\nDATA\nbad\n.\nQUIT\n";
}


void TestSmtpMailer::leadingDot()
{
    QFETCH(QString, body);

    const TMailMessage message = createMessage(body);
    SmtpServer server;
    TSmtpMailer mailer("127.0.0.1", server.port);
    const bool res = mailer.send(message);
    server.wait();

    QVERIFY(res);
    QCOMPARE(server.commands, QByteArrayList({"EHLO", "RSET", "MAIL", "RCPT", "DATA", "QUIT"}));
    QCOMPARE(server.message, message.toByteArray() + "\r\n");
}


void TestSmtpMailer::bareLineBreak()
{
    // Some servers regard a bare LF or CR as a line break
    SmtpServer server;
    TSmtpMailer mailer("127.0.0.1", server.port);
    const bool res = mailer.send(createMessage("\n.\nHello\r.\rGoodbye"));
    server.wait();

    QVERIFY(res);
    QCOMPARE(server.message.mid(server.message.indexOf("\r\n\r\n") + 4), QByteArray("\r\n.\r\nHello\r\n.\r\nGoodbye\r\n"));
    server.data.replace("\r\n", "");
    QVERIFY(!server.data.contains('\r'));
    QVERIFY(!server.data.contains('\n'));
}


#ifdef Q_OS_UNIX
void TestSmtpMailer::sendmailLeadingDot_data()
{
    leadingDot_data();
}


void TestSmtpMailer::sendmailLeadingDot()
{
    QFETCH(QString, body);

    // Behaves as sendmail, which stops reading at a line of only a dot unless -i is specified
    QTemporaryDir dir;
    QFile script(dir.filePath("sendmail"));
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("#!/bin/sh\n"
                 "cd \"$(dirname \"$0\")\"\n"
                 "echo \"$@\" > args\n"
                 "if [ \"$1\" = -i ]; then cat > mail; else awk '{ s = $0; sub(/\\r$/, \"\", s) } s == \".\" { exit } { print }' > mail; fi\n");
    script.close();
    QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    const TMailMessage message = createMessage(body);
    QVERIFY(TSendmailMailer(script.fileName()).send(message));

    QFile mail(dir.filePath("mail"));
    QVERIFY(mail.open(QIODevice::ReadOnly));
    QCOMPARE(mail.readAll().trimmed(), message.toByteArray().trimmed());

    QFile args(dir.filePath("args"));
    QVERIFY(args.open(QIODevice::ReadOnly));
    QVERIFY(args.readAll().trimmed().endsWith("to@example.com"));
}
#endif

TF_TEST_MAIN(TestSmtpMailer)
#include "main.moc"
