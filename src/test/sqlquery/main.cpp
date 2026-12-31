//
// Tests of the SQL classes with PostgreSQL and MySQL (MariaDB). The user and the
// database 'tftest' are required; see config/*.ini. The tests are skipped for a
// database that isn't available.
//
#include <TfTest/TfTest>
#include "tsqldatabasepool.h"
#include <TSqlObject>
#include <TSqlORMapper>
#include <TSqlQuery>
#include <TSqlQueryORMapper>
#include <QSqlDatabase>
#include <QSqlError>

static int currentDatabaseId = 0;


// Access to the private functions of the pool, to close a connection without
// waiting for it to be idle for 30 seconds
template <auto Open, auto Close>
struct PoolAccess {
    friend bool openDatabase(TSqlDatabasePool &pool, TSqlDatabase &db) { return (pool.*Open)(db); }
    friend void closeDatabase(TSqlDatabasePool &pool, TSqlDatabase &db) { (pool.*Close)(db); }
};
bool openDatabase(TSqlDatabasePool &pool, TSqlDatabase &db);
void closeDatabase(TSqlDatabasePool &pool, TSqlDatabase &db);
template struct PoolAccess<&TSqlDatabasePool::openDatabase, &TSqlDatabasePool::closeDatabase>;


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
    int databaseId() const override { return currentDatabaseId; }
    QString tableName() const override { return QStringLiteral("tf_item"); }

private:
    Q_OBJECT
    Q_PROPERTY(int id READ getid WRITE setid)
    T_DEFINE_PROPERTY(int, id)
    Q_PROPERTY(QString title READ gettitle WRITE settitle)
    T_DEFINE_PROPERTY(QString, title)
    Q_PROPERTY(int point READ getpoint WRITE setpoint)
    T_DEFINE_PROPERTY(int, point)
};


class TestSqlQuery : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void load_data() { addDatabases(); }
    void load();
    void loadAndPrepare_data() { addDatabases(); }
    void loadAndPrepare();
    void loadInvalid_data() { addDatabases(); }
    void loadInvalid();
    void loadMapper_data() { addDatabases(); }
    void loadMapper();
    void prepareTwo_data() { addDatabases(); }
    void prepareTwo();
    void prepareInLoop_data() { addDatabases(); }
    void prepareInLoop();
    void prepareSame_data() { addDatabases(); }
    void prepareSame();
    void prepareFailed_data() { addDatabases(); }
    void prepareFailed();
    void reopen_data() { addDatabases(); }
    void reopen();
    void saveNew_data() { addDatabases(); }
    void saveNew();
    void saveExisting_data() { addDatabases(); }
    void saveExisting();
    void saveWithId_data() { addDatabases(); }
    void saveWithId();
    void criteria_data() { addDatabases(); }
    void criteria();
    void removeAll_data() { addDatabases(); }
    void removeAll();

private:
    void addDatabases();
    int rowCount() const;

    bool _available[2] {false, false};
};


void TestSqlQuery::initTestCase()
{
    for (int id = 0; id < 2; id++) {
        const auto &settings = Tf::app()->sqlDatabaseSettings(id);
        const QString name = "tftest_check";
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(settings.value("DriverType").toString(), name);
            db.setDatabaseName(settings.value("DatabaseName").toString());
            db.setHostName(settings.value("HostName").toString());
            db.setPort(settings.value("Port").toInt());
            db.setUserName(settings.value("UserName").toString());
            db.setPassword(settings.value("Password").toString());
            db.setConnectOptions(settings.value("ConnectOptions").toString());
            _available[id] = db.open();
        }
        QSqlDatabase::removeDatabase(name);
    }
}


void TestSqlQuery::addDatabases()
{
    QTest::addColumn<int>("database");
    QTest::newRow("postgresql") << 0;
    QTest::newRow("mysql") << 1;
}


// Creates the table which has 3 rows
void TestSqlQuery::init()
{
    if (!QTest::currentDataTag()) {
        return;
    }

    QFETCH(int, database);
    if (!_available[database]) {
        QSKIP("The database is not available");
    }

    Tf::currentDatabaseContext()->rollbackTransactions();  // The previous test may have failed
    currentDatabaseId = database;
    TSqlQuery query(database);
    QVERIFY(query.exec("DROP TABLE IF EXISTS tf_item"));
    const QString serial = (database == 0) ? "SERIAL PRIMARY KEY" : "INTEGER AUTO_INCREMENT PRIMARY KEY";
    QVERIFY(query.exec("CREATE TABLE tf_item (id " + serial + ", title VARCHAR(32), point INTEGER)"));
    QVERIFY(query.exec("INSERT INTO tf_item (title, point) VALUES ('a', 1), ('b', 2), ('c', 3)"));
}


int TestSqlQuery::rowCount() const
{
    TSqlQuery query(currentDatabaseId);
    query.exec("SELECT COUNT(*) FROM tf_item");
    return query.getNextValue().toInt();
}


void TestSqlQuery::load()
{
    QFETCH(int, database);
    TSqlQuery::clearCachedQueries();

    // The 1st time from the file, and then from the cache
    for (int i = 0; i < 3; i++) {
        TSqlQuery query(database);
        QVERIFY(query.load("select_items.sql"));
        query.addBind(2).addBind("c");
        QVERIFY2(query.exec(), qUtf8Printable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value("title").toString(), QString("b"));
        QVERIFY(!query.next());

        // Without placeholders
        TSqlQuery count(database);
        QVERIFY(count.load("count_items.sql"));
        QVERIFY2(count.exec(), qUtf8Printable(count.lastError().text()));
        QCOMPARE(count.getNextValue().toInt(), 3);
    }

    TSqlQuery query(database);
    QVERIFY(!query.load("no_such_file.sql"));
}


// Another statement has been prepared before
void TestSqlQuery::loadAndPrepare()
{
    QFETCH(int, database);

    for (int i = 0; i < 2; i++) {
        TSqlQuery query(database);
        query.prepare("SELECT title FROM tf_item WHERE point = ?").addBind(3);
        QVERIFY(query.exec());
        QCOMPARE(query.getNextValue().toString(), QString("c"));

        QVERIFY(query.load("select_items.sql"));
        query.bind(0, 1).bind(1, "a");
        QVERIFY2(query.exec(), qUtf8Printable(query.lastError().text()));
        QVERIFY(query.next());
        QCOMPARE(query.value(1).toString(), QString("b"));
        QVERIFY(query.next());
        QCOMPARE(query.value(1).toString(), QString("c"));
        QVERIFY(!query.next());
    }
}


void TestSqlQuery::loadInvalid()
{
    QFETCH(int, database);

    // Fails every time
    for (int i = 0; i < 2; i++) {
        TSqlQuery query(database);
        QVERIFY(!query.load("invalid.sql"));
        QVERIFY(query.lastError().isValid());
        QVERIFY(!query.exec());
        Tf::currentDatabaseContext()->rollbackTransactions();
    }
}


void TestSqlQuery::loadMapper()
{
    QFETCH(int, database);

    TSqlQueryORMapper<ItemObject> mapper(database);
    QVERIFY(mapper.load("select_items.sql"));
    mapper.addBind(1).addBind("b");
    QVERIFY2(mapper.exec(), qUtf8Printable(mapper.lastError().text()));
    QStringList titles;
    while (mapper.next()) {
        titles << mapper.value().title;
    }
    QCOMPARE(titles, QStringList({"a", "c"}));
}


// Each object executes the statement prepared by itself
void TestSqlQuery::prepareTwo()
{
    QFETCH(int, database);

    for (int i = 0; i < 2; i++) {  // The statements have been prepared at the 2nd time
        TSqlQuery query1(database), query2(database);
        query1.prepare("SELECT title FROM tf_item WHERE point = ?").addBind(1);
        query2.prepare("SELECT point * 100 FROM tf_item WHERE point = ?").addBind(2);
        QVERIFY(query1.exec());
        QCOMPARE(query1.getNextValue().toString(), QString("a"));
        QVERIFY(query2.exec());
        QCOMPARE(query2.getNextValue().toInt(), 200);

        // Again, in the reverse order
        query2.addBind(3);
        query1.addBind(3);
        QVERIFY(query2.exec());
        QCOMPARE(query2.getNextValue().toInt(), 300);
        QVERIFY(query1.exec());
        QCOMPARE(query1.getNextValue().toString(), QString("c"));

        // load() and ORM
        TSqlQuery query3(database);
        QVERIFY(query3.load("count_items.sql"));
        TSqlQueryORMapper<ItemObject> mapper(database);
        mapper.prepare("SELECT * FROM tf_item WHERE point = ?").addBind(2);
        query1.addBind(2);
        QVERIFY(query3.exec());
        QCOMPARE(query3.getNextValue().toInt(), 3);
        QVERIFY(query1.exec());
        QCOMPARE(query1.getNextValue().toString(), QString("b"));
        QCOMPARE(mapper.execFirst().title, QString("b"));
    }
}


// Another object is used while a prepared one is executed repeatedly
void TestSqlQuery::prepareInLoop()
{
    QFETCH(int, database);

    TSqlQuery insert(database);
    insert.prepare("INSERT INTO tf_item (title, point) VALUES (?, 0)");
    for (int i = 0; i < 3; i++) {
        const QString title = "new" + QString::number(i);
        insert.addBind(title);
        QVERIFY(insert.exec());

        TSqlQuery update(database);
        update.prepare("UPDATE tf_item SET point = 9 WHERE title = ?").addBind(title);
        QVERIFY(update.exec());
        QCOMPARE(update.numRowsAffected(), 1);
    }

    QCOMPARE(rowCount(), 6);
    TSqlQuery query(database);
    query.exec("SELECT COUNT(*) FROM tf_item WHERE point = 9");
    QCOMPARE(query.getNextValue().toInt(), 3);
}


void TestSqlQuery::prepareSame()
{
    QFETCH(int, database);
    const QString sql = "SELECT title FROM tf_item WHERE point = ?";

    TSqlQuery query1(database), query2(database);
    query1.prepare(sql).addBind(1);
    query2.prepare(sql).addBind(2);
    QVERIFY(query1.exec());
    QVERIFY(query2.exec());
    QCOMPARE(query1.getNextValue().toString(), QString("a"));
    QCOMPARE(query2.getNextValue().toString(), QString("b"));
}


// An object failed to prepare doesn't execute the statement of another one
void TestSqlQuery::prepareFailed()
{
    QFETCH(int, database);

    TSqlQuery other(database);
    other.prepare("SELECT 1");
    TSqlQuery query(database);
    QVERIFY(!query.exec());  // Not prepared
    query.prepare("SELECT 1");
    query.prepare("SELECT FROM WHERE");
    QVERIFY(!query.exec());
    Tf::currentDatabaseContext()->rollbackTransactions();

    QVERIFY(other.exec());
    QCOMPARE(other.getNextValue().toInt(), 1);
}


// The connection is closed when it is idle, and opened again
void TestSqlQuery::reopen()
{
    QFETCH(int, database);
    auto *pool = TSqlDatabasePool::instance();

    for (int i = 0; i < 10; i++) {
        auto handle = pool->database(database);
        QVERIFY(handle);
        QVERIFY(handle->isPreparedStatementSupported());
        closeDatabase(*pool, *handle);
        QVERIFY(!handle->sqlDatabase().isOpen());
        QVERIFY(!handle->isPreparedStatementSupported());

        QVERIFY(openDatabase(*pool, *handle));
        QVERIFY(openDatabase(*pool, *handle));  // Even if already open
        QVERIFY(handle->isPreparedStatementSupported());
        QSqlQuery query(handle->sqlDatabase());
        QVERIFY(query.exec("SELECT 1"));
    }
}


// The auto-increment value is set to the object, though upsert is enabled
void TestSqlQuery::saveNew()
{
    QList<int> ids;
    for (int i = 0; i < 3; i++) {
        ItemObject obj;
        obj.title = "new" + QString::number(i);
        obj.point = 10 + i;
        QVERIFY2(obj.save(), qUtf8Printable(obj.error().text()));
        ids << obj.id;

        TSqlORMapper<ItemObject> mapper;
        QCOMPARE(mapper.findByPrimaryKey(obj.id).title, obj.title);
    }
    QCOMPARE(ids, QList<int>({4, 5, 6}));
    QCOMPARE(rowCount(), 6);
}


void TestSqlQuery::saveExisting()
{
    // Saves an object again after creating it
    ItemObject obj;
    obj.title = "new";
    QVERIFY(obj.save());
    const int id = obj.id;
    QVERIFY(id > 0);
    obj.title = "changed";
    QVERIFY(obj.save());
    QCOMPARE(obj.id, id);
    QCOMPARE(rowCount(), 4);

    // Saves a found object
    TSqlORMapper<ItemObject> mapper;
    ItemObject found = mapper.findByPrimaryKey(2);
    found.title = "B";
    QVERIFY(found.save());
    QCOMPARE(found.id, 2);
    QCOMPARE(rowCount(), 4);

    QCOMPARE(mapper.findByPrimaryKey(id).title, QString("changed"));
    QCOMPARE(mapper.findByPrimaryKey(2).title, QString("B"));
}


// Upsert with the primary key given by the application
void TestSqlQuery::saveWithId()
{
    TSqlORMapper<ItemObject> mapper;

    ItemObject obj;
    obj.id = 2;
    obj.title = "updated";
    QVERIFY(obj.save());
    QCOMPARE(obj.id, 2);
    QCOMPARE(rowCount(), 3);
    QCOMPARE(mapper.findByPrimaryKey(2).title, QString("updated"));

    ItemObject obj2;
    obj2.id = 100;
    obj2.title = "inserted";
    QVERIFY(obj2.save());
    QCOMPARE(obj2.id, 100);
    QCOMPARE(rowCount(), 4);
    QCOMPARE(mapper.findByPrimaryKey(100).title, QString("inserted"));
}


// The conditions must be valid also in PostgreSQL and MySQL, which check the types more or less strictly
void TestSqlQuery::criteria()
{
    TSqlORMapper<ItemObject> mapper;
    auto count = [&](const TCriteria &cri) { return mapper.findCount(cri); };

    for (const QVariant &val : {QVariant("abc"), QVariant("0 OR 1=1"), QVariant("' OR ''='"), QVariant("\\' OR 1=1 -- "), QVariant("")}) {
        for (auto op : {TSql::Equal, TSql::NotEqual, TSql::GreaterThan}) {
            QCOMPARE(count(TCriteria(ItemObject::Point, op, val)), 0);
            QCOMPARE(count(!TCriteria(ItemObject::Point, op, val)), 0);
        }
        QCOMPARE(count(TCriteria(ItemObject::Point, TSql::In, QVariantList {val, 2})), 1);
        QCOMPARE(count(TCriteria(ItemObject::Point, TSql::NotIn, QVariantList {val, 2})), 0);
        QCOMPARE(count(TCriteria(ItemObject::Point, TSql::Between, val, 5)), 0);
        QCOMPARE(count(TCriteria(ItemObject::Title, val)), 0);
    }
    QCOMPARE(count(TCriteria(ItemObject::Point, TSql::GreaterEqual, "2")), 2);
    QCOMPARE(count(TCriteria(ItemObject::Point, TSql::LessThan, "+2.5e0")), 2);
    QCOMPARE(count(TCriteria(ItemObject::Point, TSql::GreaterThan, "-1")), 3);

    QFETCH(int, database);
    for (auto type : {QMetaType::QDateTime, QMetaType::QDate, QMetaType::QTime}) {
        QCOMPARE(TSqlQuery::formatValue("abc", QMetaType(type), database), QString("NULL"));
    }

    const TCriteria in(ItemObject::Point, TSql::In, QVariantList());
    const TCriteria notIn(ItemObject::Point, TSql::NotIn, QVariantList());
    const TCriteria invalid(ItemObject::Point, TSql::Between, 1, QVariant());
    const TCriteria title(ItemObject::Title, "b");
    QCOMPARE(count(in), 0);
    QCOMPARE(count(!in), 3);
    QCOMPARE(count(notIn), 3);
    QCOMPARE(count(!notIn), 0);
    QCOMPARE(count(in || title), 1);
    QCOMPARE(count(invalid), 0);
    QCOMPARE(count(!invalid), 0);
    QCOMPARE(count(invalid || title), 1);
}


void TestSqlQuery::removeAll()
{
    TSqlORMapper<ItemObject> mapper;

    for (const TCriteria &cri : {TCriteria(ItemObject::Id, TSql::In, QVariantList()), TCriteria(ItemObject::Id, "0 OR 1=1"),
             TCriteria(ItemObject::Id, TSql::Between, 1, QVariant()), TCriteria(ItemObject::Id, TSql::NotIn, QVariant()), TCriteria(100, 1)}) {
        QCOMPARE(mapper.removeAll(cri), 0);
        QCOMPARE(mapper.updateAll(cri, ItemObject::Title, "x"), 0);
        QCOMPARE(rowCount(), 3);
    }

    // The value to be written isn't interpreted as SQL
    QCOMPARE(mapper.updateAll(TCriteria(ItemObject::Id, 1), ItemObject::Point, "10"), 1);
    QCOMPARE(mapper.findByPrimaryKey(1).point, 10);
    QCOMPARE(mapper.removeAll(TCriteria(ItemObject::Id, TSql::In, QVariantList {1, 2})), 2);
    QCOMPARE(mapper.updateAll(TCriteria(ItemObject::Id, 3), ItemObject::Point, "point+1"), -1);  // Error
}


TF_TEST_MAIN(TestSqlQuery)
#include "main.moc"
