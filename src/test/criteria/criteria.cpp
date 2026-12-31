#include <TfTest/TfTest>
#include <TCriteria>
#include <TCriteriaConverter>
#include <TSqlORMapper>
#include <TSqlObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

static const QString CONNECTION = "criteria_test";


class ItemObject : public TSqlObject {
public:
    int id {0};
    QString title;
    int point {0};

    enum PropertyIndex {
        Id = 0,
        Title,
        Point,
    };

    int primaryKeyIndex() const override { return Id; }
    int autoValueIndex() const override { return Id; }
    QString tableName() const override { return QStringLiteral("item"); }

private:
    Q_OBJECT
    Q_PROPERTY(int id READ getid WRITE setid)
    T_DEFINE_PROPERTY(int, id)
    Q_PROPERTY(QString title READ gettitle WRITE settitle)
    T_DEFINE_PROPERTY(QString, title)
    Q_PROPERTY(int point READ getpoint WRITE setpoint)
    T_DEFINE_PROPERTY(int, point)
};


class ValueObject : public TSqlObject {
public:
    qlonglong big {0};
    double rate {0};
    signed char tiny {0};
    char letter {0};
    QVariant any;
    QString str;
    QDateTime date;

    enum PropertyIndex {
        Big = 0,
        Rate,
        Tiny,
        Letter,
        Any,
        Str,
        Date,
    };

    QString tableName() const override { return QStringLiteral("val"); }

private:
    Q_OBJECT
    Q_PROPERTY(qlonglong big READ getbig WRITE setbig)
    T_DEFINE_PROPERTY(qlonglong, big)
    Q_PROPERTY(double rate READ getrate WRITE setrate)
    T_DEFINE_PROPERTY(double, rate)
    Q_PROPERTY(signed char tiny READ gettiny WRITE settiny)
    T_DEFINE_PROPERTY(signed char, tiny)
    Q_PROPERTY(char letter READ getletter WRITE setletter)
    T_DEFINE_PROPERTY(char, letter)
    Q_PROPERTY(QVariant any READ getany WRITE setany)
    T_DEFINE_PROPERTY(QVariant, any)
    Q_PROPERTY(QString str READ getstr WRITE setstr)
    T_DEFINE_PROPERTY(QString, str)
    Q_PROPERTY(QDateTime date READ getdate WRITE setdate)
    T_DEFINE_PROPERTY(QDateTime, date)
};


enum Color { Red = 1, Green = 2 };


// Returns the titles of the rows that match the criteria
static QString findTitles(const TCriteria &cri)
{
    QSqlDatabase db = QSqlDatabase::database(CONNECTION);
    QString sql = "SELECT title FROM item";
    const QString where = TCriteriaConverter<ItemObject>(cri, db).toString();
    if (!where.isEmpty()) {
        sql += " WHERE " + where;
    }
    sql += " ORDER BY title";

    QSqlQuery query(db);
    if (!query.exec(sql)) {
        return query.lastError().text() + "  " + sql;
    }

    QString ret;
    while (query.next()) {
        ret += query.value(0).toString();
    }
    return ret;
}


class TestCriteria : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void logical();
    void negate();
    void negateCombined();
    void negateEmpty();
    void largeIn_data();
    void largeIn();
    void emptyList();
    void invalidCriteria_data();
    void invalidCriteria();
    void emptyNested();
    void injection_data();
    void injection();
    void numericColumn_data();
    void numericColumn();
    void formatValue_data();
    void formatValue();
    void iteratorDecrement();
};


void TestCriteria::initTestCase()
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", CONNECTION);
    db.setDatabaseName(":memory:");
    QVERIFY(db.open());

    // Titles are a to e, points are 1 to 5
    QSqlQuery query(db);
    QVERIFY(query.exec("CREATE TABLE item (id INTEGER PRIMARY KEY, title TEXT, point INTEGER)"));
    QVERIFY(query.exec("INSERT INTO item (title, point) VALUES ('a', 1), ('b', 2), ('c', 3), ('d', 4), ('e', 5)"));
}


void TestCriteria::cleanupTestCase()
{
    QSqlDatabase::database(CONNECTION).close();
    QSqlDatabase::removeDatabase(CONNECTION);
}


void TestCriteria::logical()
{
    const TCriteria title(ItemObject::Title, "b");
    const TCriteria large(ItemObject::Point, TSql::GreaterEqual, 4);
    const TCriteria small(ItemObject::Point, TSql::LessEqual, 2);

    QCOMPARE(findTitles(TCriteria()), QString("abcde"));
    QCOMPARE(findTitles(title), QString("b"));
    QCOMPARE(findTitles(title && small), QString("b"));
    QCOMPARE(findTitles(title && large), QString());
    QCOMPARE(findTitles(title || large), QString("bde"));
    QCOMPARE(findTitles((small || large) && title), QString("b"));
}


void TestCriteria::negate()
{
    const TCriteria title(ItemObject::Title, "b");
    const TCriteria small(ItemObject::Point, TSql::LessEqual, 2);
    const TCriteria large(ItemObject::Point, TSql::GreaterEqual, 4);

    QCOMPARE(findTitles(!title), QString("acde"));
    QCOMPARE(findTitles(!!title), QString("b"));
    QCOMPARE(findTitles(!!!title), QString("acde"));
    QCOMPARE(findTitles(!title && small), QString("a"));
    QCOMPARE(findTitles(small && !title), QString("a"));
    QCOMPARE(findTitles(!small && !large), QString("c"));
    QCOMPARE(findTitles(!small || title), QString("bcde"));
}


void TestCriteria::negateCombined()
{
    const TCriteria title(ItemObject::Title, "b");
    const TCriteria small(ItemObject::Point, TSql::LessEqual, 2);
    const TCriteria large(ItemObject::Point, TSql::GreaterEqual, 4);

    QCOMPARE(findTitles(!(title && small)), QString("acde"));
    QCOMPARE(findTitles(!(small && title)), QString("acde"));
    QCOMPARE(findTitles(!(small || large)), QString("c"));
    QCOMPARE(findTitles(!(small || large) || title), QString("bc"));
    QCOMPARE(findTitles(!(!title && small)), QString("bcde"));
}


void TestCriteria::negateEmpty()
{
    // Empty criteria has no condition
    QCOMPARE(findTitles(!TCriteria()), QString("abcde"));
    QCOMPARE(findTitles(!TCriteria() && TCriteria(ItemObject::Title, "b")), QString("b"));
}


void TestCriteria::largeIn_data()
{
    QTest::addColumn<int>("count");

    QTest::newRow("1") << 1;
    QTest::newRow("999") << 999;
    QTest::newRow("1000") << 1000;
    QTest::newRow("1001") << 1001;
    QTest::newRow("2000") << 2000;
    QTest::newRow("2001") << 2001;
    QTest::newRow("3500") << 3500;
}


// The IN clause is divided if there are more than 1000 values
void TestCriteria::largeIn()
{
    QFETCH(int, count);

    // 'b' (2) is at the beginning and 'd' (4) is at the end
    QVariantList lst;
    lst << 2;
    for (int i = 1; i < count - 1; i++) {
        lst << 10000 + i;
    }
    if (count > 1) {
        lst << 4;
    }
    QCOMPARE(lst.count(), count);

    const QString in = (count > 1) ? "bd" : "b";
    const QString notIn = (count > 1) ? "ace" : "acde";
    const TCriteria title(ItemObject::Title, "b");

    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, lst)), in);
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::NotIn, lst)), notIn);
    QCOMPARE(findTitles(!TCriteria(ItemObject::Point, TSql::NotIn, lst)), in);
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, lst) && title), QString("b"));
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::NotIn, lst) || title), (count > 1) ? QString("abce") : QString("abcde"));

    const QString where = TCriteriaConverter<ItemObject>(TCriteria(ItemObject::Point, TSql::In, lst), QSqlDatabase::database(CONNECTION)).toString();
    QCOMPARE(where.count(" IN ("), (count + 999) / 1000);
    QVERIFY(!where.contains("()"));
}


// Nothing is in an empty list
void TestCriteria::emptyList()
{
    const TCriteria title(ItemObject::Title, "b");

    for (const QVariant &lst : {QVariant(QVariantList()), QVariant(QStringList()), QVariant::fromValue(QList<int>())}) {
        const TCriteria in(ItemObject::Point, TSql::In, lst);
        const TCriteria notIn(ItemObject::Point, TSql::NotIn, lst);
        QCOMPARE(findTitles(in), QString());
        QCOMPARE(findTitles(notIn), QString("abcde"));
        QCOMPARE(findTitles(!in), QString("abcde"));
        QCOMPARE(findTitles(!notIn), QString());
        QCOMPARE(findTitles(in || title), QString("b"));
        QCOMPARE(findTitles(notIn && title), QString("b"));
    }
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::GreaterThan, TSql::Any, QVariantList())), QString());
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::GreaterThan, TSql::All, QVariantList())), QString("abcde"));
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, QVariant::fromValue(QList<int> {2, 3}))), QString("bc"));
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, QStringList {"2", "3"})), QString("bc"));
}


void TestCriteria::invalidCriteria_data()
{
    QTest::addColumn<TCriteria>("criteria");

    QTest::newRow("In, null") << TCriteria(ItemObject::Point, TSql::In, QVariant());
    QTest::newRow("In, not list") << TCriteria(ItemObject::Point, TSql::In, 1);
    QTest::newRow("In, string") << TCriteria(ItemObject::Point, TSql::In, "1");
    QTest::newRow("NotIn, null") << TCriteria(ItemObject::Point, TSql::NotIn, QVariant());
    QTest::newRow("NotIn, not list") << TCriteria(ItemObject::Point, TSql::NotIn, 1);
    QTest::newRow("Between, one value") << TCriteria(ItemObject::Point, TSql::Between, 1);
    QTest::newRow("Between, null") << TCriteria(ItemObject::Point, TSql::Between, 1, QVariant());
    QTest::newRow("NotBetween, null") << TCriteria(ItemObject::Point, TSql::NotBetween, QVariant(), 1);
    QTest::newRow("Between, 3 values") << TCriteria(ItemObject::Point, TSql::Between, QVariantList {1, 2, 3});
    QTest::newRow("LikeEscape, one value") << TCriteria(ItemObject::Title, TSql::LikeEscape, "%");
    QTest::newRow("Equal, two values") << TCriteria(ItemObject::Point, TSql::Equal, 1, 2);
    QTest::newRow("Any, null") << TCriteria(ItemObject::Point, TSql::Equal, TSql::Any, QVariant());
    QTest::newRow("Any, not list") << TCriteria(ItemObject::Point, TSql::Equal, TSql::Any, 1);
    QTest::newRow("not Any nor All") << TCriteria(ItemObject::Point, TSql::Equal, TSql::Equal, 1);
    QTest::newRow("Any only") << TCriteria(ItemObject::Point, TSql::Any, 1);
    QTest::newRow("operator of MongoDB") << TCriteria(ItemObject::Point, TMongo::In, QVariantList {1});
    QTest::newRow("invalid operator") << TCriteria(ItemObject::Point, TSql::Invalid, 1);
    QTest::newRow("no such property") << TCriteria(100, 1);
    QTest::newRow("invalid property") << TCriteria(-1, 1);
    QTest::newRow("null") << TCriteria(ItemObject::Point, QVariant());
    QTest::newRow("not number") << TCriteria(ItemObject::Point, "abc");
    QTest::newRow("<> not number") << TCriteria(ItemObject::Point, TSql::NotEqual, "abc");
    QTest::newRow("NotIn, not number") << TCriteria(ItemObject::Point, TSql::NotIn, QVariantList {"abc"});
}


// An invalid condition must not match any row even if it's negated, because all rows
// could otherwise be updated or deleted
void TestCriteria::invalidCriteria()
{
    QFETCH(TCriteria, criteria);
    const TCriteria title(ItemObject::Title, "b");

    QCOMPARE(findTitles(criteria), QString());
    QCOMPARE(findTitles(!criteria), QString());
    QCOMPARE(findTitles(criteria && title), QString());
    QCOMPARE(findTitles(title && criteria), QString());
    QCOMPARE(findTitles(criteria || title), QString("b"));
}


void TestCriteria::emptyNested()
{
    const TCriteria title(ItemObject::Title, "b");
    TCriteria empty;
    empty.add(TCriteria());

    QCOMPARE(findTitles(empty), QString("abcde"));
    QCOMPARE(findTitles(empty && title), QString("b"));
    QCOMPARE(findTitles(title && empty), QString("b"));
}


void TestCriteria::injection_data()
{
    QTest::addColumn<QVariant>("value");

    for (const char *str : {"0 OR 1=1", "0) OR (1=1", "0 OR 1=1 --", "0;DROP TABLE item", "point", "1/**/OR/**/1", "(SELECT 1)", "1'", "' OR ''='",
             "1 2", "1-0", "--1", "+", ".", "1e", "", " ", "nan", "0x1", "1,2", "1\n+0", "\xd9\xa1" /* Arabic digit */}) {
        QTest::newRow(qPrintable(QString("string: %1").arg(str))) << QVariant(QString::fromUtf8(str));
    }
    QTest::newRow("bytes") << QVariant(QByteArray("0 OR 1=1"));
    QTest::newRow("URL") << QVariant(QUrl("0||1"));
    QTest::newRow("list") << QVariant(QStringList {"0 OR 1=1"});
}


// A string for a numeric column must not be interpreted as SQL
void TestCriteria::injection()
{
    QFETCH(QVariant, value);

    for (auto op : {TSql::Equal, TSql::NotEqual, TSql::LessThan, TSql::GreaterThan, TSql::LessEqual, TSql::GreaterEqual}) {
        QCOMPARE(findTitles(TCriteria(ItemObject::Point, op, value)), QString());
    }
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, QVariantList {value})), QString());
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::In, QVariantList {value, 2})), QString("b"));
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::NotIn, QVariantList {value})), QString());
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::Between, value, 5)), QString());
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, TSql::Between, QVariantList {value, 5})), QString());

    QSqlDatabase db = QSqlDatabase::database(CONNECTION);
    for (int prop : {ValueObject::Big, ValueObject::Rate, ValueObject::Tiny, ValueObject::Letter}) {
        const QString where = TCriteriaConverter<ValueObject>(TCriteria(prop, value), db).toString();
        QVERIFY2(where.endsWith("=NULL"), qPrintable(where));
    }
    for (auto op : {TSql::Between, TSql::NotBetween}) {
        const QString where = TCriteriaConverter<ValueObject>(TCriteria(ValueObject::Date, op, "abc", QDateTime::currentDateTime()), db).toString();
        QVERIFY2(where.endsWith("=NULL"), qPrintable(where));
    }
    const QString any = TCriteriaConverter<ValueObject>(TCriteria(ValueObject::Any, value), db).toString();
    QVERIFY2(any.contains("='") && any.endsWith('\''), qPrintable(any));
}


void TestCriteria::numericColumn_data()
{
    QTest::addColumn<int>("op");
    QTest::addColumn<QVariant>("value");
    QTest::addColumn<QString>("result");

    QTest::newRow("int") << (int)TSql::Equal << QVariant(2) << "b";
    QTest::newRow("string") << (int)TSql::Equal << QVariant("2") << "b";
    QTest::newRow("spaces") << (int)TSql::Equal << QVariant(" 2 ") << "b";
    QTest::newRow("bytes") << (int)TSql::Equal << QVariant(QByteArray("2")) << "b";
    QTest::newRow("sign") << (int)TSql::Equal << QVariant("+2") << "b";
    QTest::newRow("negative") << (int)TSql::GreaterThan << QVariant("-2") << "abcde";
    QTest::newRow("decimal") << (int)TSql::LessThan << QVariant("2.5") << "ab";
    QTest::newRow("no integer part") << (int)TSql::GreaterThan << QVariant(".5") << "abcde";
    QTest::newRow("exponent") << (int)TSql::LessThan << QVariant("0.3E+1") << "ab";
    QTest::newRow("double") << (int)TSql::LessThan << QVariant(2.5) << "ab";
    QTest::newRow("large double") << (int)TSql::LessThan << QVariant(1e30) << "abcde";
    QTest::newRow("bool") << (int)TSql::Equal << QVariant(true) << "a";
    QTest::newRow("enum") << (int)TSql::Equal << QVariant::fromValue(Green) << "b";
    QTest::newRow("Like") << (int)TSql::Like << QVariant("2%") << "b";
    QTest::newRow("NotLike") << (int)TSql::NotLike << QVariant("2%") << "acde";
    QTest::newRow("Like, injection") << (int)TSql::Like << QVariant("2 OR 1=1") << "";
}


void TestCriteria::numericColumn()
{
    QFETCH(int, op);
    QFETCH(QVariant, value);
    QFETCH(QString, result);
    QCOMPARE(findTitles(TCriteria(ItemObject::Point, (TSql::ComparisonOperator)op, value)), result);
}


void TestCriteria::formatValue_data()
{
    QTest::addColumn<QVariant>("value");
    QTest::addColumn<int>("type");
    QTest::addColumn<QString>("result");

    const QDateTime dt(QDate(2026, 1, 2), QTime(3, 4, 5));
    QTest::newRow("int") << QVariant(-1) << (int)QMetaType::Int << "-1";
    QTest::newRow("longlong") << QVariant(Q_INT64_C(9223372036854775807)) << (int)QMetaType::LongLong << "9223372036854775807";
    QTest::newRow("digits are kept") << QVariant("0.12345678901234567890") << (int)QMetaType::Double << "0.12345678901234567890";
    QTest::newRow("null int") << QVariant(QMetaType(QMetaType::Int)) << (int)QMetaType::Int << "NULL";
    QTest::newRow("null") << QVariant() << (int)QMetaType::Double << "NULL";
    QTest::newRow("not number") << QVariant("a'b") << (int)QMetaType::Int << "'a''b'";  // The database reports an error
    QTest::newRow("char") << QVariant(5) << (int)QMetaType::Char << "5";
    QTest::newRow("char, string") << QVariant("5") << (int)QMetaType::UChar << "5";
    QTest::newRow("string") << QVariant("a'b") << (int)QMetaType::QString << "'a''b'";
    QTest::newRow("int to string") << QVariant(5) << (int)QMetaType::QString << "'5'";
    QTest::newRow("unknown type, string") << QVariant("a'b") << (int)QMetaType::UnknownType << "'a''b'";
    QTest::newRow("unknown type, int") << QVariant(5) << (int)QMetaType::UnknownType << "5";
    QTest::newRow("variant, string") << QVariant("1 OR 1") << (int)QMetaType::QVariant << "'1 OR 1'";
    QTest::newRow("variant, int") << QVariant(5) << (int)QMetaType::QVariant << "5";
    QTest::newRow("URL") << QVariant(QUrl("a'b")) << (int)QMetaType::QUrl << "'a''b'";
    QTest::newRow("enum") << QVariant::fromValue(Green) << (int)QMetaType::UnknownType << "2";
    QTest::newRow("datetime") << QVariant(dt) << (int)QMetaType::QDateTime << "'2026-01-02T03:04:05'";
    QTest::newRow("datetime, string") << QVariant("2026-01-02T03:04:05") << (int)QMetaType::QDateTime << "'2026-01-02T03:04:05'";
    QTest::newRow("not datetime") << QVariant("a'b") << (int)QMetaType::QDateTime << "NULL";
    QTest::newRow("not date") << QVariant("a'b") << (int)QMetaType::QDate << "NULL";
    QTest::newRow("not time") << QVariant("a'b") << (int)QMetaType::QTime << "NULL";
    QTest::newRow("null datetime") << QVariant(QDateTime()) << (int)QMetaType::QDateTime << "NULL";
    QTest::newRow("bytes") << QVariant(QByteArray("a'")) << (int)QMetaType::QByteArray << "'6127'";
}


void TestCriteria::formatValue()
{
    QFETCH(QVariant, value);
    QFETCH(int, type);
    QFETCH(QString, result);
    QCOMPARE(TSqlQuery::formatValue(value, QMetaType(type), QSqlDatabase::database(CONNECTION)), result);
}


void TestCriteria::iteratorDecrement()
{
    TSqlORMapper<ItemObject>::ConstIterator it;
    it.it = 5;
    QCOMPARE((it--).it, 5);
    QCOMPARE(it.it, 4);
    QCOMPARE((--it).it, 3);
    QCOMPARE(it.it, 3);
}


TF_TEST_MAIN(TestCriteria)
#include "criteria.moc"
