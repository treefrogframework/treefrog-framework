#include <TfTest/TfTest>
#include <THttpUtility>
#include "tmailmessage.h"


class TestMailMessage : public QObject
{
    Q_OBJECT
private slots:
    void mimeEncode_data();
    void mimeEncode();
    void mimeDecode_data();
    void mimeDecode();
    void subject_data();
    void subject();
    void addAddress_data();
    void addAddress();
    void dateTime_data();
    void dateTime();
    void parse();
    void bccNotSent();
    void encoding_data();
    void encoding();
    void notEncodable();
    void timeZone_data();
    void timeZone();
};


void TestMailMessage::mimeEncode_data()
{
    QTest::addColumn<QString>("data");
    QTest::addColumn<QByteArray>("result");

    // `echo 無事？ | nkf -jM`
    QTest::newRow("1") << QString::fromUtf8("無事？") << QByteArray("=?UTF-8?B?54Sh5LqL77yf?=");
    QTest::newRow("2") << QString::fromUtf8("田") << QByteArray("=?UTF-8?B?55Sw?=");
    QTest::newRow("3") << QString::fromUtf8("あ1１aAＡい2２漢字3") << QByteArray("=?UTF-8?B?44GCMe+8kWFB77yh44GEMu+8kua8ouWtlzM=?=");
    QTest::newRow("4") << QString::fromUtf8("1１aAＡい2２漢字3") << QByteArray("=?UTF-8?B?Me+8kWFB77yh44GEMu+8kua8ouWtlzM=?=");
}


void TestMailMessage::mimeEncode()
{
    QFETCH(QString, data);
    QFETCH(QByteArray, result);

    QByteArray actl = THttpUtility::toMimeEncoded(data, "UTF-8");
    // qDebug("{}", result.data());
    // qDebug("{}", actl.data());
    QCOMPARE(result, actl);
}


void TestMailMessage::mimeDecode_data()
{
    QTest::addColumn<QString>("data");
    QTest::addColumn<QByteArray>("encoding");

    QTest::newRow("1") << QString::fromUtf8("aaaa") << QByteArray("UTF-8");
    QTest::newRow("2") << QString::fromUtf8("あいうえお") << QByteArray("UTF-8");
    QTest::newRow("3") << QString::fromUtf8("あいうえお") << QByteArray("EUC-JP");
    QTest::newRow("4") << QString::fromUtf8("０0１1２2３3４4５5６6７7８8９9") << QByteArray("UTF-8");
    QTest::newRow("5") << QString::fromUtf8("あaaa") << QByteArray("iso-2022-jp");
    QTest::newRow("6") << QString::fromUtf8("無事？") << QByteArray("UTF-8");
    QTest::newRow("7") << QString::fromUtf8("無事？") << QByteArray("shift-jis");
    QTest::newRow("8") << QString::fromUtf8("無a事？z") << QByteArray("iso-2022-jp");
    QTest::newRow("9") << QString::fromUtf8("無a事？z") << QByteArray("UTF-8");
    QTest::newRow("10") << QString::fromUtf8("無a事？z") << QByteArray("shift-jis");}


void TestMailMessage::mimeDecode()
{
    QFETCH(QString, data);
    QFETCH(QByteArray, encoding);

    QString result = THttpUtility::fromMimeEncoded(THttpUtility::toMimeEncoded(data, encoding).data());
    //qDebug("{}", THttpUtility::toMimeEncoded(data, encoding).data());
    QCOMPARE(data, result);
}

void TestMailMessage::subject_data()
{
    QTest::addColumn<QString>("subject");
    QTest::addColumn<QByteArray>("encoding");

    QTest::newRow("1") << QString::fromUtf8("無事？") << QByteArray("UTF-8");
    QTest::newRow("2") << QString::fromUtf8("こんにちは") << QByteArray("UTF-8");
}


void TestMailMessage::subject()
{
    QFETCH(QString, subject);
    QFETCH(QByteArray, encoding);

    TMailMessage msg(encoding);
    msg.setSubject(subject);
    //qDebug("{}", msg.toByteArray().data());
    QCOMPARE(subject, msg.subject());
}


void TestMailMessage::addAddress_data()
{
    QTest::addColumn<QByteArray>("encoding");
    QTest::addColumn<QByteArray>("from");
    QTest::addColumn<QByteArray>("to");
    QTest::addColumn<QByteArray>("cc");
    QTest::addColumn<QByteArray>("bcc");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QByteArray>("result");

    QTest::newRow("1") << QByteArray("UTF-8")
                       << QByteArray("aol1@aol.com")
                       << QByteArray("aol2@aol.com")
                       << QByteArray("aol3@aol.com")
                       << QByteArray("aol4@aol.com")
                       << QString::fromUtf8("無事？")
                       << QByteArray("=?UTF-8?B?54Sh5LqL77yf?= <aol1@aol.com>");

    QTest::newRow("2") << QByteArray("UTF-8")
                       << QByteArray("aol1@aol.com")
                       << QByteArray("aol2@aol.com")
                       << QByteArray("aol3@aol.com")
                       << QByteArray("aol4@aol.com")
                       << QString::fromUtf8("aoyama kazz")
                       << QByteArray("aoyama kazz <aol1@aol.com>");
}

void TestMailMessage::addAddress()
{
    QFETCH(QByteArray, encoding);
    QFETCH(QByteArray, from);
    QFETCH(QByteArray, to);
    QFETCH(QByteArray, cc);
    QFETCH(QByteArray, bcc);
    QFETCH(QString, name);
    QFETCH(QByteArray, result);

    TMailMessage msg(encoding);
    msg.setFrom(from, name);
    // qDebug("from: {}", msg.from().data());
    // qDebug("expt: {}", result.data());
    QCOMPARE(msg.from(), result);
    QCOMPARE(msg.fromAddress(), from);

    msg.addTo(to, name);
    msg.addCc(cc, name);
    msg.addBcc(bcc, name);
    QByteArrayList lst;
    lst << "aol2@aol.com" << "aol3@aol.com" << "aol4@aol.com";
    QCOMPARE(msg.recipients(), lst);
    //qDebug("{}", msg.toByteArray().data());
}

void TestMailMessage::dateTime_data()
{
    QTest::addColumn<QDateTime>("dateTime");
    QTest::addColumn<QString>("result");

    // Offset of the local time zone at the date and time, such as "+0900"
    auto offsetStr = [](const QDate &date, const QTime &time) {
#if QT_VERSION >= 0x060700
        qint64 utc = QDateTime(date, time, QTimeZone::UTC).toSecsSinceEpoch();
        qint64 local = QDateTime(date, time, QTimeZone::LocalTime).toSecsSinceEpoch();
#else
        qint64 utc = QDateTime(date, time, Qt::UTC).toSecsSinceEpoch();
        qint64 local = QDateTime(date, time, Qt::LocalTime).toSecsSinceEpoch();
#endif
        int offset = (utc - local) / 60;
        return QString("%1%2%3")
            .arg(offset >= 0 ? '+' : '-')  // "+0000" for UTC
            .arg(qAbs(offset) / 60, 2, 10, QLatin1Char('0'))
            .arg(qAbs(offset) % 60, 2, 10, QLatin1Char('0'));
    };

#if QT_VERSION >= 0x060700
    QTest::newRow("1") << QDateTime(QDate(2011,3,28), QTime(12,11,04), QTimeZone::LocalTime) << "Mon, 28 Mar 2011 12:11:04 " + offsetStr(QDate(2011,3,28), QTime(12,11,04));
    QTest::newRow("2") << QDateTime(QDate(2014,3,31), QTime( 1, 0, 0), QTimeZone::LocalTime) << "Mon, 31 Mar 2014 01:00:00 " + offsetStr(QDate(2014,3,31), QTime( 1, 0, 0));
    QTest::newRow("3") << QDateTime(QDate(2011,3,28), QTime(12,11,04), QTimeZone::UTC) << "Mon, 28 Mar 2011 12:11:04 +0000";
    QTest::newRow("4") << QDateTime(QDate(2014,3,31), QTime( 1, 0, 0), QTimeZone::UTC) << "Mon, 31 Mar 2014 01:00:00 +0000";
#else
    QTest::newRow("1") << QDateTime(QDate(2011,3,28), QTime(12,11,04), Qt::LocalTime) << "Mon, 28 Mar 2011 12:11:04 " + offsetStr(QDate(2011,3,28), QTime(12,11,04));
    QTest::newRow("2") << QDateTime(QDate(2014,3,31), QTime( 1, 0, 0), Qt::LocalTime) << "Mon, 31 Mar 2014 01:00:00 " + offsetStr(QDate(2014,3,31), QTime( 1, 0, 0));
    QTest::newRow("3") << QDateTime(QDate(2011,3,28), QTime(12,11,04), Qt::UTC) << "Mon, 28 Mar 2011 12:11:04 +0000";
    QTest::newRow("4") << QDateTime(QDate(2014,3,31), QTime( 1, 0, 0), Qt::UTC) << "Mon, 31 Mar 2014 01:00:00 +0000";

#endif
}

void TestMailMessage::dateTime()
{
    QFETCH(QDateTime, dateTime);
    QFETCH(QString, result);

    TMailMessage msg;
    msg.setDate(dateTime);

    QCOMPARE(msg.date(), result.toLatin1());
}

void TestMailMessage::parse()
{
    QString msg = QString::fromUtf8(
      u8"From: hoge <test@example.com>\n"               \
        "To: <test1@example.jp>\n"                      \
        "Cc: aoyama <test3@example.jp>\n"               \
        "Bcc: <test3@example.jp>, <test4@example.jp>\n" \
        "Date: Wed, 30 Mar 2011 19:53:04 +0900\n"       \
        "\n"                                            \
        "こんにちは,世界");

    TMailMessage mail(msg);
    //qDebug("{}", mail.toByteArray().data());
    //qDebug("{}", mail.recipients().count());
    // foreach(QByteArray ba, mail.recipients()) {
    //     qDebug("recpt: {}", ba.data());
    // }
    QCOMPARE(mail.recipients().count(), 3);
    QCOMPARE(mail.from(), QByteArray("hoge <test@example.com>"));
    QCOMPARE(mail.to(), QByteArray("<test1@example.jp>"));
    QCOMPARE(mail.cc(), QByteArray("aoyama <test3@example.jp>"));
    QCOMPARE(mail.bcc(), QByteArray("<test3@example.jp>, <test4@example.jp>"));
    QCOMPARE(mail.body(), QString::fromUtf8("こんにちは,世界"));
}


// Bcc recipients must not be disclosed in the message to be sent
void TestMailMessage::bccNotSent()
{
    TMailMessage msg;
    msg.setSubject("test");
    msg.setFrom("from@example.com");
    msg.addTo("to@example.com");
    msg.addBcc("bcc1@example.com");
    msg.addBcc("bcc2@example.com", "Secret");
    msg.setBody("hello\n");

    QByteArray data = msg.toByteArray();
    QVERIFY(!data.toLower().contains("bcc"));
    QVERIFY(!data.contains("Secret"));
    QVERIFY(data.contains("To: "));
    QVERIFY(data.endsWith("\r\n\r\nhello\r\n"));

    // Still delivered to them
    QCOMPARE(msg.recipients(), QByteArrayList({"to@example.com", "bcc1@example.com", "bcc2@example.com"}));
    QVERIFY(msg.bcc().contains("bcc1@example.com"));

    // Created from a template
    TMailMessage parsed(QString("From: a@example.com\nTo: b@example.com\nbcc: c@example.com,\n d@example.com\nSubject: s\n\nBcc: body\n"));
    data = parsed.toByteArray();
    QVERIFY(!data.contains("c@example.com"));
    QVERIFY(!data.contains("d@example.com"));
    QVERIFY(data.contains("Subject: s\r\n"));
    QVERIFY(data.endsWith("\r\n\r\nBcc: body\r\n"));
    QCOMPARE(parsed.recipients(), QByteArrayList({"b@example.com", "c@example.com", "d@example.com"}));
}


void TestMailMessage::encoding_data()
{
    QTest::addColumn<QByteArray>("encoding");
    QTest::addColumn<QByteArray>("charset");
    QTest::addColumn<QString>("text");
    QTest::addColumn<QByteArray>("encoded");

    const QString accents = QString::fromUtf8("éàü");
    const QString nihon = QString::fromUtf8("日本");
    QTest::newRow("UTF-8") << QByteArray("UTF-8") << QByteArray("UTF-8") << accents << accents.toUtf8();
    QTest::newRow("ISO-8859-1") << QByteArray("ISO-8859-1") << QByteArray("ISO-8859-1") << accents << accents.toLatin1();
    QTest::newRow("iso-8859-1") << QByteArray("iso-8859-1") << QByteArray("ISO-8859-1") << accents << accents.toLatin1();
    // Not supported, sent in UTF-8
    QTest::newRow("ISO-2022-JP") << QByteArray("ISO-2022-JP") << QByteArray("UTF-8") << nihon << nihon.toUtf8();
    QTest::newRow("Shift_JIS") << QByteArray("Shift_JIS") << QByteArray("UTF-8") << nihon << nihon.toUtf8();
    QTest::newRow("UTF-16") << QByteArray("UTF-16") << QByteArray("UTF-8") << nihon << nihon.toUtf8();
    QTest::newRow("unknown") << QByteArray("unknown") << QByteArray("UTF-8") << nihon << nihon.toUtf8();
    QTest::newRow("empty") << QByteArray() << QByteArray("UTF-8") << nihon << nihon.toUtf8();
}


void TestMailMessage::encoding()
{
    QFETCH(QByteArray, encoding);
    QFETCH(QByteArray, charset);
    QFETCH(QString, text);
    QFETCH(QByteArray, encoded);

    const QByteArray word = "=?" + charset + "?B?" + encoded.toBase64() + "?=";
    auto check = [&](const TMailMessage &msg) {
        QCOMPARE(msg.rawHeader("Content-Type"), "text/plain; charset=\"" + charset + "\"");
        QCOMPARE(msg.rawHeader("Subject"), word);
        QCOMPARE(msg.subject(), text);
        QCOMPARE(msg.from(), word + " <a@example.com>");
        QCOMPARE(msg.body(), text + "\n" + text);
        QVERIFY(msg.toByteArray().endsWith("\r\n\r\n" + encoded + "\r\n" + encoded));
    };

    TMailMessage msg(encoding);
    msg.setSubject(text);
    msg.setFrom("a@example.com", text);
    msg.setBody(text + "\n" + text);
    check(msg);
    check(TMailMessage(msg));

    // Parses a text, as TActionMailer does
    check(TMailMessage("Subject: " + text + "\nFrom: " + text + " <a@example.com>\n\n" + text + "\n" + text, encoding));
}


void TestMailMessage::notEncodable()
{
    // Characters that ISO-8859-1 doesn't have must not be lost
    const QString nihon = QString::fromUtf8("日本");
    TMailMessage msg("ISO-8859-1");
    msg.setSubject(nihon);
    QCOMPARE(msg.subject(), nihon);
    QCOMPARE(msg.rawHeader("Content-Type"), QByteArray("text/plain; charset=\"ISO-8859-1\""));

    msg.setBody(nihon);
    QCOMPARE(msg.body(), nihon);
    QVERIFY(msg.toByteArray().endsWith("\r\n\r\n" + nihon.toUtf8()));
    QCOMPARE(msg.rawHeader("Content-Type"), QByteArray("text/plain; charset=\"UTF-8\""));
}


void TestMailMessage::timeZone_data()
{
    QTest::addColumn<QByteArray>("zone");
    QTest::addColumn<QByteArray>("winter");
    QTest::addColumn<QByteArray>("summer");

    QTest::newRow("New York") << QByteArray("America/New_York") << QByteArray("-0500") << QByteArray("-0400");
    QTest::newRow("London") << QByteArray("Europe/London") << QByteArray("+0000") << QByteArray("+0100");
    QTest::newRow("Tokyo") << QByteArray("Asia/Tokyo") << QByteArray("+0900") << QByteArray("+0900");
    QTest::newRow("Kolkata") << QByteArray("Asia/Kolkata") << QByteArray("+0530") << QByteArray("+0530");
    QTest::newRow("St. John's") << QByteArray("America/St_Johns") << QByteArray("-0330") << QByteArray("-0230");
    QTest::newRow("UTC") << QByteArray("UTC") << QByteArray("+0000") << QByteArray("+0000");
}


void TestMailMessage::timeZone()
{
#ifndef Q_OS_UNIX
    QSKIP("The time zone can't be changed by TZ");
#else
    QFETCH(QByteArray, zone);
    QFETCH(QByteArray, winter);
    QFETCH(QByteArray, summer);

    const bool isSet = qEnvironmentVariableIsSet("TZ");
    const QByteArray saved = qgetenv("TZ");
    auto restore = qScopeGuard([&]() {
        if (isSet) {
            qputenv("TZ", saved);
        } else {
            qunsetenv("TZ");
        }
        tzset();
    });
    qputenv("TZ", zone);
    tzset();

    const QDateTime jan(QDate(2026, 1, 15), QTime(12, 0));
    const QDateTime jul(QDate(2026, 7, 15), QTime(12, 0));
    const QByteArray janstr = THttpUtility::toHttpDateTimeString(jan);
    const QByteArray julstr = THttpUtility::toHttpDateTimeString(jul);
    QCOMPARE(janstr, "Thu, 15 Jan 2026 12:00:00 " + winter);
    QCOMPARE(julstr, "Wed, 15 Jul 2026 12:00:00 " + summer);
    QCOMPARE(THttpUtility::fromHttpDateTimeString(janstr).toSecsSinceEpoch(), jan.toSecsSinceEpoch());
    QCOMPARE(THttpUtility::fromHttpDateTimeString(julstr).toSecsSinceEpoch(), jul.toSecsSinceEpoch());
    QCOMPARE(THttpUtility::toHttpDateTimeString(jan.toUTC()).right(5), QByteArray("+0000"));

    // Now
    const QByteArray now = THttpUtility::timeZone();
    QVERIFY(now == winter || now == summer);
    QCOMPARE(THttpUtility::toHttpDateTimeString(QDateTime::currentDateTime()).right(5), now);
#endif
}

TF_TEST_MAIN(TestMailMessage)
#include "main.moc"
