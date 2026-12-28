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
