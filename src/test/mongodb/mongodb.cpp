#include <TfTest/TfTest>
#include <TBson>
#include <TCriteria>
#include <TMongoDriver>
#include <TMongoODMapper>
#include <TMongoObject>
#include <TMongoQuery>
#include <QDateTime>
#include <QSet>
#include <QTcpServer>
#include <QTcpSocket>
#include <atomic>
#include <memory>
#include <vector>

static const QString COLLECTION = "query_test";


class BlogObject : public TMongoObject {
public:
    QString _id;
    QString title;
    int point {0};
    QStringList tags;
    QDateTime createdAt;
    QDateTime updatedAt;
    int lockRevision {0};

    enum PropertyIndex {
        Id = 0,
        Title,
        Point,
        Tags,
        CreatedAt,
        UpdatedAt,
        LockRevision,
    };

    QString collectionName() const override { return QStringLiteral("blog_test"); }
    QString objectId() const override { return _id; }
    QString &objectId() override { return _id; }

private:
    Q_OBJECT
    Q_PROPERTY(QString _id READ get_id WRITE set_id)
    T_DEFINE_PROPERTY(QString, _id)
    Q_PROPERTY(QString title READ gettitle WRITE settitle)
    T_DEFINE_PROPERTY(QString, title)
    Q_PROPERTY(int point READ getpoint WRITE setpoint)
    T_DEFINE_PROPERTY(int, point)
    Q_PROPERTY(QStringList tags READ gettags WRITE settags)
    T_DEFINE_PROPERTY(QStringList, tags)
    Q_PROPERTY(QDateTime createdAt READ getcreatedAt WRITE setcreatedAt)
    T_DEFINE_PROPERTY(QDateTime, createdAt)
    Q_PROPERTY(QDateTime updatedAt READ getupdatedAt WRITE setupdatedAt)
    T_DEFINE_PROPERTY(QDateTime, updatedAt)
    Q_PROPERTY(int lockRevision READ getlockRevision WRITE setlockRevision)
    T_DEFINE_PROPERTY(int, lockRevision)
};


// Without 'lockRevision', and with the default collection name
class PlainNoteObject : public TMongoObject {
public:
    QString _id;
    QString text;

    QString objectId() const override { return _id; }
    QString &objectId() override { return _id; }

private:
    Q_OBJECT
    Q_PROPERTY(QString _id READ get_id WRITE set_id)
    T_DEFINE_PROPERTY(QString, _id)
    Q_PROPERTY(QString text READ gettext WRITE settext)
    T_DEFINE_PROPERTY(QString, text)
};


// Returns the values of the field of the found documents
static QVariantList values(TMongoQuery &query, const QString &field)
{
    QVariantList ret;
    while (query.next()) {
        ret << query.value().value(field);
    }
    return ret;
}


static QStringList titles(TMongoODMapper<BlogObject> &mapper)
{
    QStringList ret;
    while (mapper.next()) {
        ret << mapper.value().title;
    }
    return ret;
}


static QStringList findTitles(const TCriteria &cri)
{
    TMongoODMapper<BlogObject> mapper;
    mapper.setSortOrder(BlogObject::Point);
    return mapper.find(cri) ? titles(mapper) : QStringList("error");
}


class TestMongodb : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    // TBson, without the server
    void bsonConvert_data();
    void bsonConvert();
    void bsonNested();
    void bsonArrayOrder();
    void bsonObjectId();
    void bsonGenerateObjectId();
    void bsonInsert();

    // TMongoQuery
    void insertFind_data();
    void insertFind();
    void insertObjectId();
    void insertCustomId_data();
    void insertCustomId();
    void insertDuplicate();
    void insertLarge();
    void insertTooLarge();
    void findEmpty();
    void findAll();
    void findOperators_data();
    void findOperators();
    void findNested();
    void findByIds();
    void findFields();
    void findSort();
    void findLimitOffset_data();
    void findLimitOffset();
    void findManyDocuments();
    void findInvalidOperator();
    void findOne();
    void findById();
    void count();
    void update();
    void updateSet();
    void updateUpsert();
    void updateById();
    void updateMany();
    void remove();
    void removeById();
    void driver();
    void driverPort();
    void driverUserName_data();
    void driverUserName();

    // TMongoObject, TMongoODMapper
    void collectionName();
    void objectCreate();
    void objectUpdate();
    void objectSave();
    void objectIsModified();
    void objectOptimisticLock();
    void objectRemove();
    void objectRemoveLocked();
    void objectWithoutRevision();
    void objectUpsert();
    void mapperFindOne();
    void mapperCriteria();
    void mapperArrayCriteria();
    void mapperLogicalCriteria();
    void mapperNotCriteria();
    void mapperSameProperty();
    void mapperSortLimit();
    void mapperCount();
    void mapperUpdateAll();
    void mapperRemoveAll();
    void mapperRemoveAllNot();
    void mapperInvalidCriteria_data();
    void mapperInvalidCriteria();
    void mapperEmptyCriteria();
    void numberTypes();
    void unsupportedType_data();
    void unsupportedType();
    void concurrentAccess();

private:
    void insertNumbers(int count);
    void createBlogs();

    bool _available {false};
};


void TestMongodb::initTestCase()
{
    // The tests of the server are skipped if it isn't running
    QTcpSocket socket;
    socket.connectToHost("127.0.0.1", 27017);
    _available = socket.waitForConnected(1000);
}


void TestMongodb::cleanupTestCase()
{
    if (_available) {
        init();  // removes all documents
    }
}


void TestMongodb::init()
{
    if (!_available) {
        if (QByteArray(QTest::currentTestFunction()).startsWith("bson")) {
            return;
        }
        QSKIP("MongoDB server not running on localhost:27017");
    }

    TMongoQuery(COLLECTION).remove({});
    TMongoODMapper<BlogObject>().removeAll();
    TMongoODMapper<PlainNoteObject>().removeAll();
}


void TestMongodb::cleanup()
{
    Tf::currentDatabaseContext()->release();
}


// Inserts {n: 0}, {n: 1}, ...
void TestMongodb::insertNumbers(int count)
{
    TMongoQuery query(COLLECTION);
    for (int i = 0; i < count; ++i) {
        QVariantMap doc {{"n", i}, {"even", (i % 2 == 0)}};
        QVERIFY(query.insert(doc));
    }
}

///---------------------------------------------------

void TestMongodb::bsonConvert_data()
{
    QTest::addColumn<QVariant>("value");

    QTest::newRow("int") << QVariant(123);
    QTest::newRow("int max") << QVariant(INT_MAX);
    QTest::newRow("int min") << QVariant(INT_MIN);
    QTest::newRow("int64 max") << QVariant((qint64)INT64_MAX);
    QTest::newRow("int64 min") << QVariant((qint64)INT64_MIN);
    QTest::newRow("double") << QVariant(-1.25e-10);
    QTest::newRow("true") << QVariant(true);
    QTest::newRow("false") << QVariant(false);
    QTest::newRow("string") << QVariant(QString::fromUtf8("こんにちは\r\n\"世界\" 😀"));
    QTest::newRow("empty string") << QVariant(QString(""));
    QTest::newRow("binary") << QVariant(QByteArray("\0\x01\xff\r\n", 5));
    QTest::newRow("date") << QVariant(QDateTime::fromMSecsSinceEpoch(1234567890123));
    QTest::newRow("date before 1970") << QVariant(QDateTime::fromMSecsSinceEpoch(-1001));
    QTest::newRow("list") << QVariant(QVariantList({1, "a", true, 1.5}));
    QTest::newRow("empty list") << QVariant(QVariantList());
    QTest::newRow("map") << QVariant(QVariantMap({{"a", 1}, {"b", "x"}}));
    QTest::newRow("empty map") << QVariant(QVariantMap());
    QTest::newRow("null") << QVariant();
}


void TestMongodb::bsonConvert()
{
    QFETCH(QVariant, value);

    const QVariantMap map {{"key", value}, {"last", 1}};
    const QVariantMap res = TBson::fromBson(TBson::toBson(map));
    QCOMPARE(res, map);
    QCOMPARE(res["key"].typeId(), value.typeId());
}


void TestMongodb::bsonNested()
{
    const QVariantMap map {
        {"a", QVariantMap({{"b", QVariantMap({{"c", QVariantList({1, QVariantMap({{"d", "x"}}), QVariantList({2, 3})})}})}})},
        {"日本語", "値"},
    };
    QCOMPARE(TBson::fromBson(TBson::toBson(map)), map);

    // QStringList is converted to QVariantList
    const QVariantMap res = TBson::fromBson(TBson::toBson(QVariantMap({{"list", QStringList({"a", "b"})}})));
    QCOMPARE(res["list"].toStringList(), QStringList({"a", "b"}));
    QVERIFY(TBson::fromBson(TBson::toBson(QVariantMap())).isEmpty());
}


void TestMongodb::bsonArrayOrder()
{
    // More than 10 elements
    QVariantList list;
    for (int i = 0; i < 120; ++i) {
        list << i;
    }
    const QVariantMap res = TBson::fromBson(TBson::toBson(QVariantMap({{"list", list}})));
    QCOMPARE(res["list"].toList().count(), 120);
    QCOMPARE(res["list"].toList(), list);

    // Array of documents, and nested arrays
    QVariantList list2;
    for (int i = 0; i < 12; ++i) {
        list2 << QVariant(QVariantMap({{"n", i}, {"list", list}}));
    }
    const QVariantMap map2 {{"list", list2}};
    QCOMPARE(TBson::fromBson(TBson::toBson(map2)), map2);
}


void TestMongodb::bsonObjectId()
{
    // A string of 24 hex digits is converted to an ObjectId, and vice versa
    const QString id = "0123456789abcdef01234567";
    QCOMPARE(TBson::fromBson(TBson::toBson(QVariantMap({{"_id", id}})))["_id"], QVariant(id));
    QCOMPARE(TBson::fromBson(TBson::toBson(QVariantMap({{"_id", 10}})))["_id"], QVariant(10));
    QCOMPARE(TBson::fromBson(TBson::toBson(QVariantMap({{"_id", "abc"}})))["_id"], QVariant("abc"));
}


void TestMongodb::bsonGenerateObjectId()
{
    static const QRegularExpression rx("^[0-9a-f]{24}$");
    QSet<QString> ids;
    for (int i = 0; i < 1000; ++i) {
        const QString id = TBson::generateObjectId();
        QVERIFY(rx.match(id).hasMatch());
        ids << id;
    }
    QCOMPARE(ids.count(), 1000);
}


void TestMongodb::bsonInsert()
{
    TBson bson;
    QVERIFY(bson.insert("a", 1));
    QVERIFY(bson.insert("b", "x"));
    QCOMPARE(bson.value("a"), QVariant(1));
    QCOMPARE(bson.value("b"), QVariant("x"));
    QCOMPARE(bson.value("c"), QVariant());
    QCOMPARE(bson.value("c", 5), QVariant(5));
    QVERIFY(!bson.insert("d", QVariant::fromValue(QSize(1, 2))));  // unsupported type
}

///---------------------------------------------------

void TestMongodb::insertFind_data()
{
    bsonConvert_data();
}


void TestMongodb::insertFind()
{
    QFETCH(QVariant, value);

    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"key", value}};
    QVERIFY(query.insert(doc));
    QVERIFY(query.lastErrorString().isEmpty());
    const QVariantMap res = query.findOne();
    QCOMPARE(res, doc);
    QCOMPARE(res["key"].typeId(), value.typeId());
}


void TestMongodb::insertObjectId()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc1 {{"n", 1}};
    QVariantMap doc2;  // empty document
    QVERIFY(query.insert(doc1));
    QVERIFY(query.insert(doc2));
    QCOMPARE(doc1["_id"].toString().length(), 24);  // generated
    QCOMPARE(doc2["_id"].toString().length(), 24);
    QVERIFY(doc1["_id"] != doc2["_id"]);
    QCOMPARE(query.findById(doc1["_id"].toString()), doc1);
    QCOMPARE(query.findById(doc2["_id"].toString()), doc2);
}


void TestMongodb::insertCustomId_data()
{
    QTest::addColumn<QVariant>("id");

    QTest::newRow("ObjectId") << QVariant("0123456789abcdef01234567");
    QTest::newRow("int") << QVariant(100);
    QTest::newRow("string") << QVariant("my-id");
    QTest::newRow("utf8 string") << QVariant(QString::fromUtf8("識別子"));
}


void TestMongodb::insertCustomId()
{
    QFETCH(QVariant, id);

    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"_id", id}, {"n", 1}};
    QVERIFY(query.insert(doc));
    QCOMPARE(doc["_id"], id);  // not changed
    QCOMPARE(query.findById(id.toString()), doc);
    QVERIFY(query.removeById(doc));
    QCOMPARE(query.count(), 0);
}


void TestMongodb::insertDuplicate()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"n", 1}};
    QVERIFY(query.insert(doc));
    QVERIFY(query.lastErrorString().isEmpty());
    doc["n"] = 2;
    QVERIFY(!query.insert(doc));  // same _id
    QVERIFY(query.lastErrorString().contains("duplicate key"));

    // The error is cleared by the next operation
    QCOMPARE(query.count(), 1);
    QVERIFY(query.lastErrorString().isEmpty());
    QCOMPARE(query.findOne()["n"].toInt(), 1);
}


void TestMongodb::insertLarge()
{
    TMongoQuery query(COLLECTION);
    const QByteArray data(10 * 1024 * 1024, 'x');
    QVariantMap doc {{"data", data}};
    QVERIFY(query.insert(doc));
    QVERIFY(query.findOne()["data"].toByteArray() == data);  // not to print a large value
}


void TestMongodb::insertTooLarge()
{
    // The max document size is 16MB
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"data", QByteArray(17 * 1024 * 1024, 'x')}};
    QVERIFY(!query.insert(doc));
    QVERIFY(!query.lastErrorString().isEmpty());

    QVariantMap small {{"n", 1}};
    QVERIFY(query.insert(small));
    QCOMPARE(query.count(), 1);
}


void TestMongodb::findEmpty()
{
    TMongoQuery query(COLLECTION);
    QVERIFY(!query.next());  // before find()
    QVERIFY(query.value().isEmpty());

    QVERIFY(query.find());
    QVERIFY(!query.next());
    QVERIFY(query.value().isEmpty());
    QVERIFY(query.findOne().isEmpty());

    // No such collection
    TMongoQuery none("no_such_collection");
    QVERIFY(none.find());
    QVERIFY(!none.next());
    QCOMPARE(none.count(), 0);
    QCOMPARE(none.remove({}), 0);
}


void TestMongodb::findAll()
{
    insertNumbers(3);
    TMongoQuery query(COLLECTION);
    QVERIFY(query.find());

    QSet<int> found;
    while (query.next()) {
        const QVariantMap doc = query.value();
        QCOMPARE(query.value(), doc);  // can be called repeatedly
        found << doc["n"].toInt();
    }
    QCOMPARE(found, QSet<int>({0, 1, 2}));
    QVERIFY(!query.next());
    QVERIFY(query.value().isEmpty());

    // Finds again in the middle of the results
    QVERIFY(query.find());
    QVERIFY(query.next());
    QVERIFY(query.find({{"n", 2}}));
    QCOMPARE(values(query, "n"), QVariantList{2});
}


void TestMongodb::findOperators_data()
{
    QTest::addColumn<QVariantMap>("criteria");
    QTest::addColumn<QVariantList>("expected");

    auto op = [](const QString &name, const QVariant &value) {
        return QVariantMap({{"n", QVariantMap({{name, value}})}});
    };
    QTest::newRow("equal") << QVariantMap({{"n", 3}}) << QVariantList{3};
    QTest::newRow("$ne") << op("$ne", 3) << QVariantList({0, 1, 2, 4, 5});
    QTest::newRow("$lt") << op("$lt", 2) << QVariantList({0, 1});
    QTest::newRow("$gte") << op("$gte", 4) << QVariantList({4, 5});
    QTest::newRow("$in") << op("$in", QVariantList({1, 5, 9})) << QVariantList({1, 5});
    QTest::newRow("$nin") << op("$nin", QVariantList({0, 1, 2})) << QVariantList({3, 4, 5});
    QTest::newRow("$mod") << op("$mod", QVariantList({3, 1})) << QVariantList({1, 4});
    QTest::newRow("range") << QVariantMap({{"n", QVariantMap({{"$gt", 1}, {"$lt", 4}})}}) << QVariantList({2, 3});
    QTest::newRow("two fields") << QVariantMap({{"n", QVariantMap({{"$gt", 1}})}, {"even", true}}) << QVariantList({2, 4});
    QTest::newRow("$or") << QVariantMap({{"$or", QVariantList({QVariantMap({{"n", 0}}), QVariantMap({{"n", 5}})})}}) << QVariantList({0, 5});
    QTest::newRow("not found") << QVariantMap({{"n", 100}}) << QVariantList();
    QTest::newRow("other type") << QVariantMap({{"n", "3"}}) << QVariantList();
    QTest::newRow("no such field") << QVariantMap({{"x", 1}}) << QVariantList();
}


void TestMongodb::findOperators()
{
    QFETCH(QVariantMap, criteria);
    QFETCH(QVariantList, expected);

    insertNumbers(6);
    TMongoQuery query(COLLECTION);
    QVERIFY(query.find(criteria, {{"n", 1}}));
    QCOMPARE(values(query, "n"), expected);
    QCOMPARE(query.count(criteria), (int)expected.count());
}


void TestMongodb::findNested()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc1 {{"n", 1}, {"user", QVariantMap({{"name", "taro"}, {"age", 20}})}, {"tags", QVariantList({"a", "b"})}};
    QVariantMap doc2 {{"n", 2}, {"user", QVariantMap({{"name", "hanako"}, {"age", 30}})}, {"tags", QVariantList({"b", "c"})}};
    QVERIFY(query.insert(doc1));
    QVERIFY(query.insert(doc2));

    QCOMPARE(query.findOne({{"user.name", "hanako"}}), doc2);
    QCOMPARE(query.findOne({{"user.age", QVariantMap({{"$lt", 25}})}}), doc1);
    QCOMPARE(query.findOne({{"tags", "c"}}), doc2);  // an element of the array
    QCOMPARE(query.count({{"tags", "b"}}), 2);
}


void TestMongodb::findByIds()
{
    TMongoQuery query(COLLECTION);
    const auto in = [](const QVariant &ids) { return QVariantMap({{"_id", QVariantMap({{"$in", ids}})}}); };

    // int and string
    for (int i = 0; i < 3; ++i) {
        QVariantMap doc {{"_id", i}};
        QVERIFY(query.insert(doc));
    }
    QVariantMap doc {{"_id", "abc"}};
    QVERIFY(query.insert(doc));
    QCOMPARE(query.count(in(QVariantList({0, 2, "abc", 9}))), 3);
    QCOMPARE(query.count({{"_id", QVariantMap({{"$gte", 1}})}}), 2);

    // ObjectId
    QStringList ids;
    for (int i = 0; i < 3; ++i) {
        QVariantMap doc {{"n", i}};
        QVERIFY(query.insert(doc));
        ids << doc["_id"].toString();
    }
    QCOMPARE(query.count(in(ids.mid(0, 2))), 2);
    QCOMPARE(query.count(in(QVariantList({ids[2], 1}))), 2);
    QCOMPARE(query.count({{"_id", QVariantMap({{"$ne", ids[0]}})}}), 6);
    QCOMPARE(query.findOne({{"_id", QVariantMap({{"$gt", ids[1]}})}})["_id"].toString(), ids[2]);
    QCOMPARE(query.remove(in(ids)), 3);
    QCOMPARE(query.count(), 4);

    // Embedded document
    QVariantMap doc2 {{"_id", QVariantMap({{"a", 1}, {"b", "x"}})}, {"n", 1}};
    QVERIFY(query.insert(doc2));
    QCOMPARE(query.findOne({{"_id", doc2["_id"]}}), doc2);
}


void TestMongodb::findFields()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"a", 1}, {"b", 2}, {"c", QVariantMap({{"d", 3}, {"e", 4}})}};
    QVERIFY(query.insert(doc));
    const QString id = doc["_id"].toString();

    // _id is always returned
    QCOMPARE(query.findOne({}, {"a"}), QVariantMap({{"_id", id}, {"a", 1}}));
    QCOMPARE(query.findOne({}, {"a", "c.d"}), QVariantMap({{"_id", id}, {"a", 1}, {"c", QVariantMap({{"d", 3}})}}));
    QCOMPARE(query.findById(id, {"b"}), QVariantMap({{"_id", id}, {"b", 2}}));
    QCOMPARE(query.findOne({}, {"x"}), QVariantMap({{"_id", id}}));

    QVERIFY(query.find({}, {}, {"b"}));
    QVERIFY(query.next());
    QCOMPARE(query.value(), QVariantMap({{"_id", id}, {"b", 2}}));
}


void TestMongodb::findSort()
{
    insertNumbers(5);
    TMongoQuery query(COLLECTION);
    QVERIFY(query.find({}, {{"n", 1}}));
    QCOMPARE(values(query, "n"), QVariantList({0, 1, 2, 3, 4}));
    QVERIFY(query.find({}, {{"n", -1}}));
    QCOMPARE(values(query, "n"), QVariantList({4, 3, 2, 1, 0}));
    // Sorted by the name of the key, because of QVariantMap
    QVERIFY(query.find({}, {{"even", -1}, {"n", -1}}));
    QCOMPARE(values(query, "n"), QVariantList({4, 2, 0, 3, 1}));
}


void TestMongodb::findLimitOffset_data()
{
    QTest::addColumn<int>("limit");
    QTest::addColumn<int>("offset");
    QTest::addColumn<QVariantList>("expected");

    QTest::newRow("none") << 0 << 0 << QVariantList({0, 1, 2, 3, 4});
    QTest::newRow("limit") << 2 << 0 << QVariantList({0, 1});
    QTest::newRow("offset") << 0 << 3 << QVariantList({3, 4});
    QTest::newRow("both") << 2 << 1 << QVariantList({1, 2});
    QTest::newRow("beyond the end") << 10 << 4 << QVariantList{4};
    QTest::newRow("no document") << 10 << 5 << QVariantList();
    QTest::newRow("negative") << -1 << -1 << QVariantList({0, 1, 2, 3, 4});  // ignored
}


void TestMongodb::findLimitOffset()
{
    QFETCH(int, limit);
    QFETCH(int, offset);
    QFETCH(QVariantList, expected);

    insertNumbers(5);
    TMongoQuery query(COLLECTION);
    query.setLimit(limit);
    query.setOffset(offset);
    QCOMPARE(query.limit(), limit);
    QCOMPARE(query.offset(), offset);
    QVERIFY(query.find({}, {{"n", 1}}));
    QCOMPARE(values(query, "n"), expected);
}


void TestMongodb::findManyDocuments()
{
    // The cursor gets the documents in several batches
    constexpr int COUNT = 1000;
    insertNumbers(COUNT);
    TMongoQuery query(COLLECTION);
    QVERIFY(query.find({}, {{"n", 1}}));
    int n = 0;
    while (query.next()) {
        QCOMPARE(query.value()["n"].toInt(), n++);
    }
    QCOMPARE(n, COUNT);
}


void TestMongodb::findInvalidOperator()
{
    insertNumbers(1);
    TMongoQuery query(COLLECTION);
    const QVariantMap criteria {{"n", QVariantMap({{"$noSuchOperator", 1}})}};
    query.find(criteria);
    QVERIFY(!query.next());
    QCOMPARE(query.count(criteria), -1);
    QVERIFY(query.lastErrorString().contains("$noSuchOperator"));
    QCOMPARE(query.remove(criteria), -1);
    QCOMPARE(query.update(criteria, {{"n", 2}}), -1);
    QCOMPARE(query.updateMany(criteria, {{"n", 2}}), -1);
    QCOMPARE(query.count(), 1);  // still available
}


void TestMongodb::findOne()
{
    insertNumbers(3);
    TMongoQuery query(COLLECTION);
    QCOMPARE(query.findOne({{"n", 1}})["n"].toInt(), 1);
    QVERIFY(query.findOne({{"n", 3}}).isEmpty());
    query.setOffset(2);  // not used in findOne()
    QCOMPARE(query.findOne({{"n", 1}})["n"].toInt(), 1);
}


void TestMongodb::findById()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"n", 1}};
    QVERIFY(query.insert(doc));
    QCOMPARE(query.findById(doc["_id"].toString()), doc);
    QVERIFY(query.findById(TBson::generateObjectId()).isEmpty());  // not exist
    QVERIFY(query.findById("abc").isEmpty());
    QVERIFY(query.findById("").isEmpty());
}


void TestMongodb::count()
{
    TMongoQuery query(COLLECTION);
    QCOMPARE(query.count(), 0);
    insertNumbers(5);
    QCOMPARE(query.count(), 5);
    QCOMPARE(query.count({{"even", true}}), 3);
    query.setLimit(1);  // not used in count()
    QCOMPARE(query.count(), 5);
}


void TestMongodb::update()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"a", 1}, {"b", 2}};
    QVERIFY(query.insert(doc));

    // Other fields are not changed
    QCOMPARE(query.update({{"a", 1}}, {{"b", 3}, {"c", "new"}}), 1);
    QVariantMap expected = doc;
    expected["b"] = 3;
    expected["c"] = "new";
    QCOMPARE(query.findOne(), expected);

    QCOMPARE(query.update({{"a", 1}}, {{"b", 3}}), 0);  // same value
    QCOMPARE(query.update({{"a", 100}}, {{"b", 4}}), 0);  // not found
    QCOMPARE(query.findOne(), expected);

    // _id in the document is ignored
    QCOMPARE(query.update({{"a", 1}}, {{"_id", "x"}, {"b", 5}}), 1);
    QCOMPARE(query.findOne()["_id"], doc["_id"]);

    // Only one document is updated
    QVariantMap doc2 {{"a", 1}};
    QVERIFY(query.insert(doc2));
    QCOMPARE(query.update({{"a", 1}}, {{"z", 1}}), 1);
    QCOMPARE(query.count({{"z", 1}}), 1);
}


void TestMongodb::updateSet()
{
    TMongoQuery query(COLLECTION);
    QVariantMap doc {{"a", 1}, {"b", 2}, {"user", QVariantMap({{"name", "taro"}, {"age", 20}})}};
    QVERIFY(query.insert(doc));

    const QVariantMap upd {{"$set", QVariantMap({{"user.age", 21}})}, {"$inc", QVariantMap({{"a", 10}})}, {"$unset", QVariantMap({{"b", ""}})}};
    QCOMPARE(query.update({}, upd), 1);
    doc.remove("b");
    doc["a"] = 11;
    doc["user"] = QVariantMap({{"name", "taro"}, {"age", 21}});
    QCOMPARE(query.findOne(), doc);
    QCOMPARE(query.updateMany({}, upd), 1);
    QCOMPARE(query.findOne()["a"].toInt(), 21);
}


void TestMongodb::updateUpsert()
{
    TMongoQuery query(COLLECTION);
    QCOMPARE(query.update({{"key", "k"}}, {{"n", 1}}, false), 0);
    QCOMPARE(query.count(), 0);

    // Inserted, but the modified count is 0
    QCOMPARE(query.update({{"key", "k"}}, {{"n", 1}}, true), 0);
    QCOMPARE(query.count(), 1);
    QVariantMap doc = query.findOne({{"key", "k"}});
    QCOMPARE(doc["n"].toInt(), 1);
    QCOMPARE(doc["_id"].toString().length(), 24);

    QCOMPARE(query.update({{"key", "k"}}, {{"n", 2}}, true), 1);
    QCOMPARE(query.count(), 1);
    QCOMPARE(query.findOne()["n"].toInt(), 2);
}


void TestMongodb::updateById()
{
    TMongoQuery query(COLLECTION);
    insertNumbers(2);
    QVariantMap doc = query.findOne({{"n", 1}});
    doc["n"] = 10;
    QVERIFY(query.updateById(doc));
    QCOMPARE(query.findById(doc["_id"].toString()), doc);
    QCOMPARE(query.count({{"n", 0}}), 1);  // not changed

    QVERIFY(!query.updateById({{"_id", TBson::generateObjectId()}, {"n", 1}}));  // not exist
    QVERIFY(!query.updateById({{"n", 1}}));  // no _id
    QCOMPARE(query.count(), 2);
}


void TestMongodb::updateMany()
{
    TMongoQuery query(COLLECTION);
    insertNumbers(5);
    QCOMPARE(query.updateMany({{"even", true}}, {{"mark", "x"}}), 3);
    QCOMPARE(query.count({{"mark", "x"}}), 3);
    QCOMPARE(query.updateMany({{"n", QVariantMap({{"$lt", 2}})}}, {{"mark", "x"}}), 1);  // one of two has it already
    QCOMPARE(query.updateMulti({}, {{"mark", "y"}}), 5);
    QCOMPARE(query.updateMany({{"n", 100}}, {{"mark", "z"}}), 0);
    QCOMPARE(query.count({{"mark", "y"}}), 5);
}


void TestMongodb::remove()
{
    TMongoQuery query(COLLECTION);
    insertNumbers(5);
    QCOMPARE(query.remove({{"n", 100}}), 0);
    QCOMPARE(query.remove({{"even", false}}), 2);
    QCOMPARE(query.count(), 3);
    QCOMPARE(query.remove({}), 3);
    QCOMPARE(query.count(), 0);
}


void TestMongodb::removeById()
{
    TMongoQuery query(COLLECTION);
    insertNumbers(2);
    const QVariantMap doc = query.findOne({{"n", 1}});
    QVERIFY(query.removeById(doc));
    QVERIFY(!query.removeById(doc));  // already removed
    QVERIFY(!query.removeById({{"n", 0}}));  // no _id
    QCOMPARE(query.count(), 1);
    QCOMPARE(query.findOne()["n"].toInt(), 0);
}


void TestMongodb::driver()
{
    insertNumbers(3);
    auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::MongoDB);
    auto *driver = dynamic_cast<TMongoDriver *>(db->driver());
    QVERIFY(driver);
    QVERIFY(driver->isOpen());
    QVERIFY(!driver->serverVersion().isEmpty());
    QVERIFY(driver->serverVersionNumber() >= 0x030200);
    QVERIFY(driver->getCollectionNames().contains(COLLECTION));

    QVariantMap reply;
    QVERIFY(driver->removeOne(COLLECTION, {}, &reply));
    QCOMPARE(reply["deletedCount"].toInt(), 1);
    QCOMPARE(driver->count(COLLECTION, {}), 2);
}


void TestMongodb::driverPort()
{
    // No server is running on the port 1
    const QString opts = "connectTimeoutMS=300&serverSelectionTimeoutMS=300";
    {
        TMongoDriver driver;
        QVERIFY(driver.open("treefrog_test", "", "", "127.0.0.1", 1, opts));
        QVERIFY(driver.serverVersion().isEmpty());
    }
    {
        // The port of the host name takes precedence
        TMongoDriver driver;
        QVERIFY(driver.open("treefrog_test", "", "", "127.0.0.1:1", 27017, opts));
        QVERIFY(driver.serverVersion().isEmpty());
    }
    {
        TMongoDriver driver;
        QVERIFY(driver.open("treefrog_test", "", "", "127.0.0.1", 27017, opts));
        QVERIFY(!driver.serverVersion().isEmpty());
    }
}


void TestMongodb::driverUserName_data()
{
    QTest::addColumn<QString>("user");
    QTest::addColumn<QString>("password");

    QTest::newRow("no user") << "" << "";
    QTest::newRow("user") << "user" << "";
    QTest::newRow("user and password") << "user" << "password";
}


void TestMongodb::driverUserName()
{
    QFETCH(QString, user);
    QFETCH(QString, password);

    // Checks if the driver connects to the specified host
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    TMongoDriver driver;
    driver.open("treefrog_test", user, password, "127.0.0.1", server.serverPort(), "connectTimeoutMS=300&serverSelectionTimeoutMS=300");
    QVERIFY(server.waitForNewConnection(1000));
}

///---------------------------------------------------

void TestMongodb::collectionName()
{
    QCOMPARE(BlogObject().collectionName(), QString("blog_test"));
    QCOMPARE(PlainNoteObject().collectionName(), QString("plain_note"));  // from the class name
}


void TestMongodb::objectCreate()
{
    const QDateTime start = QDateTime::currentDateTime().addMSecs(-1);
    BlogObject blog;
    QVERIFY(blog.isNull());
    QVERIFY(blog.isNew());
    blog.title = QString::fromUtf8("題名");
    blog.point = 5;
    blog.tags = QStringList({"a", "b"});
    QVERIFY(blog.create());
    QVERIFY(!blog.isNull());
    QCOMPARE(blog._id.length(), 24);
    QCOMPARE(blog.lockRevision, 1);
    QVERIFY(blog.createdAt >= start && blog.createdAt <= QDateTime::currentDateTime());
    QVERIFY(blog.updatedAt >= start);

    const BlogObject found = TMongoODMapper<BlogObject>().findByObjectId(blog._id);
    QVERIFY(!found.isNull());
    QCOMPARE(found._id, blog._id);
    QCOMPARE(found.title, blog.title);
    QCOMPARE(found.point, 5);
    QCOMPARE(found.tags, blog.tags);
    QCOMPARE(found.createdAt, blog.createdAt);
    QCOMPARE(found.updatedAt, blog.updatedAt);
    QCOMPARE(found.lockRevision, 1);
}


void TestMongodb::objectUpdate()
{
    BlogObject blog;
    blog.title = "old";
    QVERIFY(!blog.update());  // not created
    QVERIFY(blog.create());
    const QDateTime createdAt = blog.createdAt;
    const QDateTime updatedAt = blog.updatedAt;
    Tf::msleep(10);

    blog.title = "new";
    QVERIFY(blog.update());
    QCOMPARE(blog.lockRevision, 2);
    QVERIFY(blog.updatedAt > updatedAt);

    TMongoODMapper<BlogObject> mapper;
    const BlogObject found = mapper.findByObjectId(blog._id);
    QCOMPARE(found.title, QString("new"));
    QCOMPARE(found.lockRevision, 2);
    QCOMPARE(found.createdAt, createdAt);
    QCOMPARE(found.updatedAt, blog.updatedAt);
    QCOMPARE(mapper.findCount(), 1);
}


void TestMongodb::objectSave()
{
    BlogObject blog;
    blog.title = "1";
    QVERIFY(blog.save());  // created
    const QString id = blog._id;
    blog.title = "2";
    QVERIFY(blog.save());  // updated
    QCOMPARE(blog._id, id);
    QCOMPARE(blog.lockRevision, 2);
    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.findCount(), 1);
    QCOMPARE(mapper.findOne().title, QString("2"));
}


void TestMongodb::objectIsModified()
{
    BlogObject blog;
    blog.title = "1";
    QVERIFY(!blog.isModified());  // new
    QVERIFY(blog.create());
    QVERIFY(!blog.isModified());
    blog.title = "2";
    QVERIFY(blog.isModified());
    QVERIFY(blog.reload());  // restores the values
    QCOMPARE(blog.title, QString("1"));
    QVERIFY(!blog.isModified());
    blog.clear();
    QVERIFY(blog.isNull());
    QVERIFY(!blog.reload());
}


void TestMongodb::objectOptimisticLock()
{
    BlogObject blog;
    blog.title = "0";
    QVERIFY(blog.create());

    TMongoODMapper<BlogObject> mapper;
    BlogObject a = mapper.findByObjectId(blog._id);
    BlogObject b = mapper.findByObjectId(blog._id);
    a.title = "a";
    QVERIFY(a.update());

    b.title = "b";
    bool thrown = false;
    try {
        b.update();
    } catch (KvsException &) {
        thrown = true;
    }
    QVERIFY(thrown);
    QCOMPARE(mapper.findByObjectId(blog._id).title, QString("a"));
}


void TestMongodb::objectRemove()
{
    BlogObject blog;
    QVERIFY(!blog.remove());  // not created
    QVERIFY(blog.create());
    BlogObject other;
    QVERIFY(other.create());

    QVERIFY(blog.remove());
    TMongoODMapper<BlogObject> mapper;
    QVERIFY(mapper.findByObjectId(blog._id).isNull());
    QCOMPARE(mapper.findCount(), 1);
}


void TestMongodb::objectRemoveLocked()
{
    BlogObject blog;
    QVERIFY(blog.create());
    TMongoODMapper<BlogObject> mapper;
    BlogObject old = mapper.findByObjectId(blog._id);
    QVERIFY(blog.update());

    bool thrown = false;
    try {
        old.remove();
    } catch (KvsException &) {
        thrown = true;
    }
    QVERIFY(thrown);
    QCOMPARE(mapper.findCount(), 1);
}


void TestMongodb::objectWithoutRevision()
{
    PlainNoteObject note;
    note.text = "1";
    QVERIFY(note.create());
    TMongoODMapper<PlainNoteObject> mapper;
    PlainNoteObject other = mapper.findByObjectId(note._id);
    QCOMPARE(other.text, QString("1"));

    // The last one wins
    note.text = "2";
    QVERIFY(note.update());
    other.text = "3";
    QVERIFY(other.update());
    QCOMPARE(mapper.findOne().text, QString("3"));

    QVERIFY(note.remove());
    QVERIFY(!other.remove());  // already removed, without an exception
    QVERIFY(!other.update());
    QCOMPARE(mapper.findCount(), 0);
}


void TestMongodb::objectUpsert()
{
    TMongoODMapper<BlogObject> mapper;
    BlogObject blog;
    blog.title = "key";
    blog.point = 1;
    bool inserted = blog.upsert({{"title", "key"}});
    QCOMPARE(mapper.findCount(), 1);
    QCOMPARE(mapper.findOne().point, 1);
    QCOMPARE(mapper.findOne().lockRevision, 1);

    blog.point = 2;
    QVERIFY(blog.upsert({{"title", "key"}}));
    QCOMPARE(mapper.findCount(), 1);
    QCOMPARE(mapper.findOne().point, 2);
    QVERIFY(inserted);
    QVERIFY(!blog.upsert({{"title", QVariantMap({{"$noSuchOperator", 1}})}}));  // error
    QCOMPARE(mapper.findCount(), 1);
}


// title:  a    b    c    d    e
// point:  1    2    3    4    5
// tags:   -    0    0,1  0-2  0-3
void TestMongodb::createBlogs()
{
    for (int i = 0; i < 5; ++i) {
        BlogObject blog;
        blog.title = QString(QChar('a' + i));
        blog.point = i + 1;
        for (int j = 0; j < i; ++j) {
            blog.tags << QString::number(j);
        }
        QVERIFY(blog.create());
    }
}


void TestMongodb::mapperFindOne()
{
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.findOne(TCriteria(BlogObject::Title, "c")).point, 3);
    QCOMPARE(mapper.findFirst(TCriteria(BlogObject::Title, "b")).point, 2);
    QCOMPARE(mapper.findFirstBy(BlogObject::Point, 4).title, QString("d"));
    QVERIFY(mapper.findFirstBy(BlogObject::Point, 100).isNull());
    QVERIFY(mapper.findByObjectId(TBson::generateObjectId()).isNull());
    QVERIFY(mapper.findByObjectId("").isNull());
    QVERIFY(!mapper.findOne().isNull());
}


void TestMongodb::mapperCriteria()
{
    createBlogs();
    const int p = BlogObject::Point;
    QCOMPARE(findTitles(TCriteria()), QStringList({"a", "b", "c", "d", "e"}));
    QCOMPARE(findTitles(TCriteria(p, 3)), QStringList({"c"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::Equal, 3)), QStringList({"c"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::NotEqual, 3)), QStringList({"a", "b", "d", "e"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::LessThan, 3)), QStringList({"a", "b"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::LessEqual, 3)), QStringList({"a", "b", "c"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::GreaterThan, 3)), QStringList({"d", "e"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::GreaterEqual, 3)), QStringList({"c", "d", "e"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::In, QVariantList({1, 5, 9}))), QStringList({"a", "e"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::NotIn, QVariantList({1, 5, 9}))), QStringList({"b", "c", "d"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::Mod, QVariantList({2, 1}))), QStringList({"a", "c", "e"}));
    QCOMPARE(findTitles(TCriteria(p, TMongo::Exists)).count(), 5);
    QCOMPARE(findTitles(TCriteria(p, TMongo::NotExists)), QStringList());
    QCOMPARE(findTitles(TCriteria(p, TMongo::Type, 16)).count(), 5);  // int32
    QCOMPARE(findTitles(TCriteria(p, TMongo::Type, 2)), QStringList());  // string
}


void TestMongodb::mapperArrayCriteria()
{
    createBlogs();
    const int t = BlogObject::Tags;
    QCOMPARE(findTitles(TCriteria(t, TMongo::Size, 0)), QStringList({"a"}));
    QCOMPARE(findTitles(TCriteria(t, TMongo::Size, 2)), QStringList({"c"}));
    QCOMPARE(findTitles(TCriteria(t, TMongo::All, QVariantList({"0", "2"}))), QStringList({"d", "e"}));
    QCOMPARE(findTitles(TCriteria(t, "1")), QStringList({"c", "d", "e"}));
}


void TestMongodb::mapperLogicalCriteria()
{
    createBlogs();
    const TCriteria title(BlogObject::Title, "b");
    const TCriteria large(BlogObject::Point, TMongo::GreaterEqual, 4);
    const TCriteria small(BlogObject::Point, TMongo::LessEqual, 2);

    QCOMPARE(findTitles(title && small), QStringList({"b"}));
    QCOMPARE(findTitles(title && large), QStringList());
    QCOMPARE(findTitles(title || large), QStringList({"b", "d", "e"}));
    QCOMPARE(findTitles(small || large), QStringList({"a", "b", "d", "e"}));

    TCriteria cri(BlogObject::Title, "a");
    cri.addOr(BlogObject::Title, "c");
    QCOMPARE(findTitles(cri), QStringList({"a", "c"}));
    cri.add(BlogObject::Point, 3);  // (a or c) and point is 3
    QCOMPARE(findTitles(cri), QStringList({"c"}));
}


void TestMongodb::mapperNotCriteria()
{
    createBlogs();
    const TCriteria title(BlogObject::Title, "b");
    const TCriteria large(BlogObject::Point, TMongo::GreaterEqual, 4);
    const TCriteria small(BlogObject::Point, TMongo::LessEqual, 2);

    QCOMPARE(findTitles(!title), QStringList({"a", "c", "d", "e"}));
    QCOMPARE(findTitles(!large), QStringList({"a", "b", "c"}));
    QCOMPARE(findTitles(!!large), QStringList({"d", "e"}));
    QCOMPARE(findTitles(!TCriteria(BlogObject::Tags, TMongo::Size, 0)), QStringList({"b", "c", "d", "e"}));

    // Combined criteria
    QCOMPARE(findTitles(!(title && small)), QStringList({"a", "c", "d", "e"}));
    QCOMPARE(findTitles(!(small && title)), QStringList({"a", "c", "d", "e"}));
    QCOMPARE(findTitles(!(title || large)), QStringList({"a", "c"}));
    QCOMPARE(findTitles(!title && small), QStringList({"a"}));
    QCOMPARE(findTitles(small && !title), QStringList({"a"}));
    QCOMPARE(findTitles(!small && !large), QStringList({"c"}));
    QCOMPARE(findTitles(!small || title), QStringList({"b", "c", "d", "e"}));

    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.findCount(!title), 4);
}


void TestMongodb::mapperSameProperty()
{
    // Two conditions for a property
    createBlogs();
    const TCriteria range = TCriteria(BlogObject::Point, TMongo::GreaterThan, 1) && TCriteria(BlogObject::Point, TMongo::LessThan, 4);
    QCOMPARE(findTitles(range), QStringList({"b", "c"}));
    QCOMPARE(findTitles(range && TCriteria(BlogObject::Point, TMongo::NotEqual, 2)), QStringList({"c"}));

    // (a or b or c) and (b or c or d)
    const TCriteria or1 = TCriteria(BlogObject::Title, "a") || TCriteria(BlogObject::Point, TMongo::In, QVariantList({2, 3}));
    const TCriteria or2 = TCriteria(BlogObject::Title, "d") || TCriteria(BlogObject::Point, TMongo::In, QVariantList({2, 3}));
    QCOMPARE(findTitles(or1 && or2), QStringList({"b", "c"}));
}


void TestMongodb::mapperSortLimit()
{
    createBlogs();
    {
        TMongoODMapper<BlogObject> mapper;
        mapper.orderBy(BlogObject::Title, Tf::DescendingOrder).limit(2).offset(1);
        QVERIFY(mapper.find());
        QCOMPARE(titles(mapper), QStringList({"d", "c"}));
    }
    {
        TMongoODMapper<BlogObject> mapper;
        mapper.orderBy("point", Tf::AscendingOrder);
        mapper.orderBy("no_such_field", Tf::DescendingOrder);  // ignored
        mapper.setLimit(3);
        QVERIFY(mapper.find());
        QCOMPARE(titles(mapper), QStringList({"a", "b", "c"}));
        QVERIFY(mapper.findBy(BlogObject::Title, "e"));
        QCOMPARE(titles(mapper), QStringList({"e"}));
        QVERIFY(mapper.findIn(BlogObject::Title, {"d", "b"}));
        QCOMPARE(titles(mapper), QStringList({"b", "d"}));
        QVERIFY(mapper.value().isNull());  // no more documents
    }
}


void TestMongodb::mapperCount()
{
    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.findCount(), 0);
    createBlogs();
    QCOMPARE(mapper.findCount(), 5);
    QCOMPARE(mapper.findCount(TCriteria(BlogObject::Point, TMongo::GreaterThan, 3)), 2);
    QCOMPARE(mapper.findCountBy(BlogObject::Title, "a"), 1);
    QCOMPARE(mapper.findCountBy(BlogObject::Title, "x"), 0);
}


void TestMongodb::mapperUpdateAll()
{
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    const TCriteria cri(BlogObject::Point, TMongo::GreaterThan, 3);
    QCOMPARE(mapper.updateAll(cri, BlogObject::Title, "x"), 2);
    QCOMPARE(mapper.findCountBy(BlogObject::Title, "x"), 2);

    const QMap<int, QVariant> values {{BlogObject::Title, "y"}, {BlogObject::Point, 10}};
    QCOMPARE(mapper.updateAll(TCriteria(BlogObject::Title, "x"), values), 2);
    QCOMPARE(mapper.findCount(TCriteria(BlogObject::Title, "y") && TCriteria(BlogObject::Point, 10)), 2);
    QCOMPARE(mapper.updateAll(TCriteria(BlogObject::Title, "none"), BlogObject::Point, 0), 0);
    QCOMPARE(mapper.updateAll(TCriteria(), 100, 0), -1);  // no such property
}


void TestMongodb::mapperRemoveAll()
{
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.removeAll(TCriteria(BlogObject::Title, "none")), 0);
    QCOMPARE(mapper.removeAll(TCriteria(BlogObject::Point, TMongo::LessThan, 3)), 2);
    QCOMPARE(mapper.findCount(), 3);
    QCOMPARE(mapper.removeAll(), 3);
    QCOMPARE(mapper.findCount(), 0);
}


void TestMongodb::mapperRemoveAllNot()
{
    // Removes all but 'b'
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    QCOMPARE(mapper.removeAll(!TCriteria(BlogObject::Title, "b")), 4);
    QCOMPARE(findTitles(TCriteria()), QStringList({"b"}));
}


void TestMongodb::mapperInvalidCriteria_data()
{
    QTest::addColumn<TCriteria>("criteria");

    QTest::newRow("Between") << TCriteria(BlogObject::Point, TSql::Between, 1, 2);
    QTest::newRow("Like") << TCriteria(BlogObject::Title, TSql::Like, "a%");
    QTest::newRow("TSql::In") << TCriteria(BlogObject::Point, TSql::In, QVariantList {1});
    QTest::newRow("IsNull") << TCriteria(BlogObject::Title, TSql::IsNull);
    QTest::newRow("Any") << TCriteria(BlogObject::Point, TSql::Equal, TSql::Any, QVariantList {1});
    QTest::newRow("Equal, two values") << TCriteria(BlogObject::Point, TSql::Equal, 1, 2);
    QTest::newRow("invalid operator") << TCriteria(BlogObject::Point, TMongo::Invalid, 1);
    QTest::newRow("no such property") << TCriteria(100, 1);
    QTest::newRow("invalid property") << TCriteria(-1, 1);
}


// An invalid condition must not match any document even if it's negated, because all
// documents could otherwise be updated or removed
void TestMongodb::mapperInvalidCriteria()
{
    QFETCH(TCriteria, criteria);
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    const int all = mapper.findCount();
    QVERIFY(all > 1);
    const TCriteria first(BlogObject::Point, 1);
    QCOMPARE(mapper.findCount(first), 1);

    QCOMPARE(mapper.findCount(criteria), 0);
    QCOMPARE(mapper.findCount(!criteria), 0);
    QCOMPARE(mapper.findCount(!!criteria), 0);
    QCOMPARE(mapper.findCount(criteria && first), 0);
    QCOMPARE(mapper.findCount(first && criteria), 0);
    QCOMPARE(mapper.findCount(criteria || first), 1);
    QCOMPARE(mapper.findCount(!(criteria || first)), 0);
    QCOMPARE(mapper.findCount(!(criteria && first)), all - 1);  // The same as SQL
    QCOMPARE(mapper.findCount(criteria && criteria), 0);
    QCOMPARE(mapper.findCount(criteria || !criteria), 0);
    QCOMPARE(findTitles(criteria), QStringList());
    QCOMPARE(mapper.updateAll(criteria, BlogObject::Title, "x"), 0);
    QCOMPARE(mapper.removeAll(criteria), 0);
    QCOMPARE(mapper.removeAll(!criteria), 0);
    QCOMPARE(mapper.findCount(), all);
}


void TestMongodb::mapperEmptyCriteria()
{
    createBlogs();
    TMongoODMapper<BlogObject> mapper;
    const int all = mapper.findCount();
    const TCriteria first(BlogObject::Point, 1);

    const TCriteria in(BlogObject::Point, TMongo::In, QVariantList());
    const TCriteria notIn(BlogObject::Point, TMongo::NotIn, QVariantList());
    QCOMPARE(mapper.findCount(in), 0);
    QCOMPARE(mapper.findCount(!in), all);
    QCOMPARE(mapper.findCount(notIn), all);
    QCOMPARE(mapper.findCount(!notIn), 0);

    // Empty criteria has no condition
    TCriteria empty;
    empty.add(TCriteria());
    QCOMPARE(mapper.findCount(empty), all);
    QCOMPARE(mapper.findCount(empty && first), 1);
    QCOMPARE(mapper.findCount(empty || first), 1);
    QCOMPARE(mapper.findCount(first || empty), 1);
}


void TestMongodb::numberTypes()
{
    insertNumbers(3);
    TMongoQuery query(COLLECTION);
    const int expected = query.count({{"n", 1}});
    QCOMPARE(expected, 1);

    for (const QVariant &val : {QVariant(1u), QVariant(Q_UINT64_C(1)), QVariant::fromValue(1L), QVariant::fromValue(1UL),
             QVariant::fromValue((short)1), QVariant::fromValue((ushort)1), QVariant(1.0f)}) {
        QCOMPARE(query.count({{"n", val}}), expected);
        QCOMPARE(query.count({{"n", QVariantMap {{"$nin", QVariantList {val}}}}}), 3 - expected);
    }
    QCOMPARE(TBson::fromBson(TBson::toBson({{"a", 4000000000u}}))["a"].toLongLong(), Q_INT64_C(4000000000));
}


void TestMongodb::unsupportedType_data()
{
    QTest::addColumn<QVariantMap>("criteria");
    const QVariant date = QDate(2026, 1, 2);
    const QVariant url = QUrl("a");

    QTest::newRow("value") << QVariantMap {{"n", date}};
    QTest::newRow("before another") << QVariantMap {{"a", url}, {"n", 1}};
    QTest::newRow("operator") << QVariantMap {{"n", QVariantMap {{"$ne", date}}}};
    QTest::newRow("$nin") << QVariantMap {{"n", QVariantMap {{"$nin", QVariantList {date}}}}};
    QTest::newRow("$or") << QVariantMap {{"$or", QVariantList {QVariantMap {{"n", 1}}, QVariantMap {{"n", date}}}}};
    QTest::newRow("_id") << QVariantMap {{"_id", QVariantMap {{"$nin", QVariantList {QVariantMap {{"a", date}}}}}}};
    QTest::newRow("QList<int>") << QVariantMap {{"n", QVariantMap {{"$nin", QVariant::fromValue(QList<int> {1})}}}};
    QTest::newRow("too large number") << QVariantMap {{"n", Q_UINT64_C(18446744073709551615)}};
}


// The condition must not be ignored
void TestMongodb::unsupportedType()
{
    QFETCH(QVariantMap, criteria);
    insertNumbers(3);
    TMongoQuery query(COLLECTION);
    QVERIFY(query.find());

    QVERIFY(!query.find(criteria));
    QVERIFY(!query.lastErrorString().isEmpty());
    QVERIFY(!query.next());  // Not the previous result
    QVERIFY(query.findOne(criteria).isEmpty());
    QCOMPARE(query.count(criteria), -1);
    QCOMPARE(query.update(criteria, {{"x", 1}}), -1);
    QCOMPARE(query.update(criteria, {{"x", 1}}, true), -1);
    QCOMPARE(query.updateMany(criteria, {{"x", 1}}), -1);
    QCOMPARE(query.remove(criteria), -1);
    QCOMPARE(query.count(), 3);
    QCOMPARE(query.count({{"x", 1}}), 0);
}


void TestMongodb::concurrentAccess()
{
    constexpr int THREADS = 8;
    constexpr int COUNT = 100;
    std::atomic<int> errors {0};
    QVariantMap counter {{"_id", "counter"}, {"n", 0}};
    QVERIFY(TMongoQuery(COLLECTION).insert(counter));

    std::vector<std::unique_ptr<QThread>> threads;
    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back(QThread::create([&errors, i]() {
            TDatabaseContext context;
            TDatabaseContext::setCurrentDatabaseContext(&context);
            {
                TMongoQuery query(COLLECTION);
                for (int j = 0; j < COUNT; ++j) {
                    QVariantMap doc {{"thread", i}, {"n", j}};
                    if (!query.insert(doc) || query.findById(doc["_id"].toString()) != doc
                        || query.update({{"_id", "counter"}}, {{"$set", QVariantMap({{"last", doc["_id"]}})}, {"$inc", QVariantMap({{"n", 1}})}}) != 1) {
                        errors++;
                    }
                }
                if (query.count({{"thread", i}}) != COUNT) {
                    errors++;
                }
            }
            TDatabaseContext::setCurrentDatabaseContext(nullptr);
        }));
    }
    for (auto &th : threads) {
        th->start();
    }
    for (auto &th : threads) {
        th->wait();
    }

    TMongoQuery query(COLLECTION);
    QCOMPARE(errors.load(), 0);
    QCOMPARE(query.count(), THREADS * COUNT + 1);
    QCOMPARE(query.findById("counter")["n"].toInt(), THREADS * COUNT);
}


TF_TEST_MAIN(TestMongodb)
#include "mongodb.moc"
