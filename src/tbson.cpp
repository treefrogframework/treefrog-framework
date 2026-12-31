/* Copyright (c) 2012-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <QStringList>
#include <QtEndian>
#include <TBson>
#include <atomic>
extern "C" {
#include <mongoc/mongoc.h>
#include <bson/bson.h>
}

/*!
  \class TBson
  \brief The TBson class represents a Binary JSON for MongoDB.
*/

TBson::TBson() :
    _bsonData(bson_new())
{
}


TBson::~TBson()
{
    bson_destroy((bson_t *)_bsonData);
}


TBson::TBson(const TBsonObject *bson)
{
    _bsonData = (bson) ? bson_copy((const bson_t *)bson) : bson_new();
}


QVariant TBson::value(const QString &key, const QVariant &defaultValue) const
{
    return fromBson(*this).value(key, defaultValue);
}


QVariantMap TBson::fromBson(const TBson &bson)
{
    return TBson::fromBson(bson.constData());
}


namespace {

bool toVariant(const bson_iter_t *it, QVariant &value);


QVariantMap toVariantMap(const bson_t *bson)
{
    QVariantMap ret;
    bson_iter_t it;

    if (bson_iter_init(&it, bson)) {
        while (bson_iter_next(&it)) {
            QVariant value;
            if (toVariant(&it, value)) {
                ret[QString::fromUtf8(bson_iter_key(&it))] = value;
            }
        }
    }
    return ret;
}


// Keeps the order of the elements
QVariantList toVariantList(const bson_t *bson)
{
    QVariantList ret;
    bson_iter_t it;

    if (bson_iter_init(&it, bson)) {
        while (bson_iter_next(&it)) {
            QVariant value;
            if (toVariant(&it, value)) {
                ret << value;
            }
        }
    }
    return ret;
}


// Converts the current element. Returns false if the type is not supported.
bool toVariant(const bson_iter_t *it, QVariant &value)
{
    bson_type_t t = bson_iter_type(it);

    switch (t) {
    case BSON_TYPE_EOD:
        return false;

    case BSON_TYPE_DOUBLE:
        value = bson_iter_double(it);
        break;

    case BSON_TYPE_UTF8:
        value = QString::fromUtf8(bson_iter_utf8(it, nullptr));
        break;

    case BSON_TYPE_ARRAY: {
        const uint8_t *docbuf = nullptr;
        uint32_t doclen = 0;
        bson_t sub[1];

        bson_iter_array(it, &doclen, &docbuf);
        if (bson_init_static(sub, docbuf, doclen)) {
            value = toVariantList(sub);
        }
        break;
    }

    case BSON_TYPE_DOCUMENT: {
        const uint8_t *docbuf = nullptr;
        uint32_t doclen = 0;
        bson_t sub[1];

        bson_iter_document(it, &doclen, &docbuf);
        if (bson_init_static(sub, docbuf, doclen)) {
            value = toVariantMap(sub);
        }
        break;
    }

    case BSON_TYPE_BINARY: {
        const uint8_t *binary = nullptr;
        bson_subtype_t subtype = BSON_SUBTYPE_BINARY;
        uint32_t len = 0;

        bson_iter_binary(it, &subtype, &len, &binary);
        if (binary) {
            value = QByteArray((char *)binary, len);
        }
        break;
    }

    case BSON_TYPE_UNDEFINED:
        value = QVariant();
        break;

    case BSON_TYPE_OID: {
        char oidhex[25];
        bson_oid_to_string(bson_iter_oid(it), oidhex);
        value = QString(oidhex);
        break;
    }

    case BSON_TYPE_BOOL:
        value = (bool)bson_iter_bool(it);
        break;

    case BSON_TYPE_DATE_TIME: {
        QDateTime date;
        date.setMSecsSinceEpoch(bson_iter_date_time(it));
        value = date;
        break;
    }

    case BSON_TYPE_NULL:
        value = QVariant();
        break;

    case BSON_TYPE_REGEX:
        value = QRegularExpression(QLatin1String(bson_iter_regex(it, nullptr)));
        break;

    case BSON_TYPE_CODE:
        value = QString(bson_iter_code(it, nullptr));
        break;

    case BSON_TYPE_SYMBOL:
        value = QString(bson_iter_symbol(it, nullptr));
        break;

    case BSON_TYPE_INT32:
        value = bson_iter_int32(it);
        break;

    case BSON_TYPE_INT64:
        value = (qint64)bson_iter_int64(it);
        break;

    case BSON_TYPE_CODEWSCOPE:  // FALLTHRU
    case BSON_TYPE_TIMESTAMP:  // FALLTHRU (internal use)
        // do nothing
        return false;

    default:
        Tf::error("fromBson() unknown type: {}", (int)t);
        return false;
    }
    return true;
}

}


QVariantMap TBson::fromBson(const TBsonObject *obj)
{
    return toVariantMap((const bson_t *)obj);
}


// Returns true if the value is a map of operators, such as {"$in": [...]}
static bool isOperatorMap(const QVariant &value)
{
    if (value.typeId() != QMetaType::QVariantMap) {
        return false;
    }
    const QVariantMap map = value.toMap();
    return !map.isEmpty() && map.firstKey().startsWith('$');
}


// Returns true if the value of '_id' is converted as a scalar
static bool isScalarId(const QVariant &value)
{
    const int type = value.typeId();
    return type != QMetaType::QVariantMap && type != QMetaType::QVariantList && type != QMetaType::QStringList;
}


// Returns true if appendBsonValue() can convert the value
static bool isConvertibleValue(const QString &key, const QVariant &value, bool isId = false)
{
    isId |= (key == QLatin1String("_id"));
    if (isId && isScalarId(value)) {
        return true;
    }

    switch (value.typeId()) {
    case QMetaType::QVariantMap: {
        isId &= isOperatorMap(value);
        const QVariantMap map = value.toMap();
        for (auto it = map.begin(); it != map.end(); ++it) {
            if (!isConvertibleValue(it.key(), it.value(), isId)) {
                return false;
            }
        }
        return true;
    }

    case QMetaType::QVariantList: {
        const QVariantList list = value.toList();
        for (auto &var : list) {
            if (!isConvertibleValue(QString(), var, isId)) {
                return false;
            }
        }
        return true;
    }

    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return value.toULongLong() <= (qulonglong)INT64_MAX;

    case QMetaType::Int:
    case QMetaType::QString:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::LongLong:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Bool:
    case QMetaType::QDateTime:
    case QMetaType::QByteArray:
    case QMetaType::QStringList:
    case QMetaType::UnknownType:
        return true;

    default:
        return false;
    }
}


// If the 'isId' is true, the value is converted as a value of '_id'
static bool appendBsonValue(bson_t *bson, const QString &key, const QVariant &value, bool isId = false)
{
    static const QLatin1String oidkey("_id");
    bool ok = true;
    auto type = value.typeId();

    // _id
    isId |= (key == oidkey);
    if (isId && isOperatorMap(value)) {
        // The operands are also values of _id
        bson_t child;
        const QVariantMap map = value.toMap();
        BSON_APPEND_DOCUMENT_BEGIN(bson, qUtf8Printable(key), &child);
        for (auto it = map.begin(); it != map.end(); ++it) {
            ok &= appendBsonValue(&child, it.key(), it.value(), true);
        }
        bson_append_document_end(bson, &child);
        return ok;
    }

    if (isId && isScalarId(value)) {
        QByteArray oidVal = value.toByteArray();
        if (oidVal.length() == 24) {
            // ObjectId
            bson_oid_t oid;
            bson_oid_init_from_string(&oid, oidVal.data());
            BSON_APPEND_OID(bson, qUtf8Printable(key), &oid);
        } else {
            int id = value.toInt(&ok);
            if (ok) {
                BSON_APPEND_INT32(bson, qUtf8Printable(key), id);
            } else {
                BSON_APPEND_UTF8(bson, qUtf8Printable(key), value.toString().toUtf8().data());
            }
        }
        return true;
    }

    switch (type) {
    case QMetaType::Int:
    case QMetaType::Short:
    case QMetaType::UShort:
        BSON_APPEND_INT32(bson, qUtf8Printable(key), value.toInt(&ok));
        break;

    case QMetaType::QString:
        BSON_APPEND_UTF8(bson, qUtf8Printable(key), value.toString().toUtf8().data());
        break;

    case QMetaType::ULong:
    case QMetaType::ULongLong:
        if (value.toULongLong() > (qulonglong)INT64_MAX) {
            Tf::error("toBson() too large number  name:{}", key);
            ok = false;
            break;
        }
        [[fallthrough]];
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::LongLong:
        BSON_APPEND_INT64(bson, qUtf8Printable(key), value.toLongLong(&ok));
        break;

    case QMetaType::QVariantMap:
        BSON_APPEND_DOCUMENT(bson, qUtf8Printable(key), (const bson_t *)TBson::toBson(value.toMap()).constData());
        break;

    case QMetaType::Double:
    case QMetaType::Float:
        BSON_APPEND_DOUBLE(bson, qUtf8Printable(key), value.toDouble(&ok));
        break;

    case QMetaType::Bool:
        BSON_APPEND_BOOL(bson, qUtf8Printable(key), value.toBool());
        break;

    case QMetaType::QDateTime: {
        BSON_APPEND_DATE_TIME(bson, qUtf8Printable(key), value.toDateTime().toMSecsSinceEpoch());
        break;
    }

    case QMetaType::QByteArray: {
        QByteArray ba = value.toByteArray();
        BSON_APPEND_BINARY(bson, qUtf8Printable(key), BSON_SUBTYPE_BINARY, (uint8_t *)ba.constData(), ba.length());
        break;
    }

    case QMetaType::QVariantList:  // FALLTHRU
    case QMetaType::QStringList: {
        bson_t child;
#if MONGOC_CHECK_VERSION(2, 3, 0)
        BSON_APPEND_ARRAY_UNSAFE_BEGIN(bson, qUtf8Printable(key), &child);
#else
        BSON_APPEND_ARRAY_BEGIN(bson, qUtf8Printable(key), &child);
#endif

        int i = 0;
        for (auto &var : (const QList<QVariant> &)value.toList()) {
            appendBsonValue(&child, QString::number(i++), var, isId);
        }
        bson_append_array_end(bson, &child);
        break;
    }

    case QMetaType::UnknownType:
        BSON_APPEND_UNDEFINED(bson, qUtf8Printable(key));
        break;

    default:
        Tf::error("toBson() failed to convert  name:{}  type:{}", key, type);
        ok = false;
        break;
    }
    return ok;
}


static void appendBson(TBsonObject *bson, const QVariantMap &map)
{
    for (auto it = map.begin(); it != map.end(); ++it) {
        bool res = appendBsonValue((bson_t *)bson, qUtf8Printable(it.key()), it.value());
        if (!res) {
            break;
        }
    }
}


bool TBson::insert(const QString &key, const QVariant &value)
{
    return appendBsonValue((bson_t *)_bsonData, key, value);
}


TBson TBson::toBson(const QVariantMap &map)
{
    TBson ret;
    if (!map.isEmpty()) {
        appendBson(ret.data(), map);
    }
    return ret;
}


TBson TBson::toBson(const QString &op, const QVariantMap &map)
{
    TBson ret;
    if (!op.isEmpty()) {
        BSON_APPEND_DOCUMENT((bson_t *)ret.data(), qUtf8Printable(op), (const bson_t *)TBson::toBson(map).constData());
    }
    return ret;
}


TBson TBson::toBson(const QVariantMap &query, const QVariantMap &orderBy)
{
    TBson ret;
    bson_t child;

    // query clause
    BSON_APPEND_DOCUMENT_BEGIN((bson_t *)ret.data(), "$query", &child);
    appendBson(&child, query);
    bson_append_document_end((bson_t *)ret.data(), &child);

    // orderBy clause
    if (!orderBy.isEmpty()) {
        BSON_APPEND_DOCUMENT_BEGIN((bson_t *)ret.data(), "$orderby", &child);
        appendBson(&child, orderBy);
        bson_append_document_end((bson_t *)ret.data(), &child);
    }

    return ret;
}


TBson TBson::toBson(const QStringList &lst)
{
    TBson ret;
    for (auto &str : lst) {
        bool res = appendBsonValue((bson_t *)ret.data(), qUtf8Printable(str), 1);
        if (!res)
            break;
    }
    return ret;
}


/*!
  Returns true if all values in the \a map can be converted to BSON, including the
  ones in the nested maps and lists. toBson() ends the conversion at a value that
  can't be converted, so check the conditions of a query by this function.
*/
bool TBson::isConvertible(const QVariantMap &map)
{
    for (auto it = map.begin(); it != map.end(); ++it) {
        if (!isConvertibleValue(it.key(), it.value())) {
            return false;
        }
    }
    return true;
}


QString TBson::generateObjectId()
{
    bson_oid_t oid;
    bson_oid_init(&oid, nullptr);

    QByteArray oidhex = QByteArray((char *)&oid, sizeof(oid)).toHex();
    return QLatin1String(oidhex.data());
}

/*
  ObjectId is a 12-byte BSON type, constructed using:
    a 4-byte value representing the seconds since the Unix epoch,
    a 3-byte machine identifier,
    a 2-byte process id, and
    a 3-byte counter, starting with a random value.
*/

/* BSON dump
    auto str = bson_as_json(bson, nullptr);
    printf("%s\n", str);
    bson_free(str);
*/
