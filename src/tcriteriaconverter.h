#pragma once
#include "tsystemglobal.h"
#include <QMetaObject>
#include <QVariant>
#include <TCriteria>
#include <TGlobal>
#include <TSqlQuery>

namespace TSql {
T_CORE_EXPORT QString formatArg(int op);
T_CORE_EXPORT QString formatArg(int op, const QString &a);
T_CORE_EXPORT QString formatArg(int op, const QString &a1, const QString &a2);
T_CORE_EXPORT QString formatOperand(const QVariant &val, const QMetaType &type, const QSqlDatabase &database);
T_CORE_EXPORT QString constantCondition(bool value);
T_CORE_EXPORT QString invalidCondition(const QString &name, int op);
}

/*!
  TCriteriaData class is a class for criteria data objects.
  \sa TCriteria
 */
class T_CORE_EXPORT TCriteriaData {
public:
    TCriteriaData();
    TCriteriaData(const TCriteriaData &other);
    TCriteriaData(int property, int op);
    TCriteriaData(int property, int op, const QVariant &val);
    TCriteriaData(int property, int op, const QVariant &val1, const QVariant &val2);
    TCriteriaData(int property, int op1, int op2, const QVariant &val);
    bool isEmpty() const;

    int property {-1};
    QMetaType varType {QMetaType::UnknownType};
    int op1 {TSql::Invalid};
    int op2 {TSql::Invalid};
    QVariant val1;
    QVariant val2;
};


inline TCriteriaData::TCriteriaData()
{
}


inline TCriteriaData::TCriteriaData(const TCriteriaData &other) :
    property(other.property), op1(other.op1), op2(other.op2), val1(other.val1), val2(other.val2)
{
}


inline TCriteriaData::TCriteriaData(int property, int op) :
    property(property), op1(op), op2(TSql::Invalid)
{
}


inline TCriteriaData::TCriteriaData(int property, int op, const QVariant &val) :
    property(property), op1(op), op2(TSql::Invalid), val1(val)
{
}


inline TCriteriaData::TCriteriaData(int property, int op, const QVariant &val1, const QVariant &val2) :
    property(property), op1(op), op2(TSql::Invalid), val1(val1), val2(val2)
{
}


inline TCriteriaData::TCriteriaData(int property, int op1, int op2, const QVariant &val) :
    property(property), op1(op1), op2(op2), val1(val)
{
}


inline bool TCriteriaData::isEmpty() const
{
    return (property < 0 || op1 == TSql::Invalid);
}

Q_DECLARE_METATYPE(TCriteriaData)


template <class T>
class TCriteriaConverter {
public:
    TCriteriaConverter(const TCriteria &cri, const QSqlDatabase &db, const QString &aliasTableName = QString()) :
        _criteria(cri), _database(db), _tableAlias(aliasTableName) { }
    QString toString() const;
    QMetaType variantType(int property) const;
    QString propertyName(int property, const QSqlDriver *driver, const QString &aliasTableName = QString()) const;
    static QString getPropertyName(int property, const QSqlDriver *driver, const QString &aliasTableName = QString());

protected:
    static QString getPropertyName(const QMetaObject *metaObject, int property, const QSqlDriver *driver, const QString &aliasTableName);
    QString criteriaToString(const QVariant &cri) const;
    static QString criteriaToString(const QString &propertyName, const QMetaType &varType, TSql::ComparisonOperator op, const QVariant &val1, const QVariant &val2, const QSqlDatabase &database);
    static QString criteriaToString(const QString &propertyName, const QMetaType &varType, TSql::ComparisonOperator op1, TSql::ComparisonOperator op2, const QVariant &val, const QSqlDatabase &database);
    static bool isList(const QVariant &val);
    static QString concat(const QString &s1, TCriteria::LogicalOperator op, const QString &s2);

private:
    T _obj;
    TCriteria _criteria;
    QSqlDatabase _database;
    QString _tableAlias;
};


template <class T>
inline QString TCriteriaConverter<T>::toString() const
{
    return criteriaToString(QVariant::fromValue(_criteria));
}


template <class T>
inline QString TCriteriaConverter<T>::criteriaToString(const QVariant &var) const
{
    QString sqlString;
    sqlString.reserve(1024);

    if (var.isNull()) {
        return QString();
    }

    if (var.canConvert<TCriteria>()) {
        TCriteria cri = var.value<TCriteria>();
        if (cri.isEmpty()) {
            return QString();
        }
        sqlString = concat(criteriaToString(cri.first()), cri.logicalOperator(),
            criteriaToString(cri.second()));

    } else if (var.canConvert<TCriteriaData>()) {
        TCriteriaData cri = var.value<TCriteriaData>();
        QString name = propertyName(cri.property, _database.driver(), _tableAlias);
        if (cri.isEmpty() || name.isEmpty()) {
            return TSql::invalidCondition(name, cri.op1);
        }
        cri.varType = variantType(cri.property);

        if (cri.op2 != TSql::Invalid) {
            sqlString = criteriaToString(name, cri.varType, (TSql::ComparisonOperator)cri.op1, (TSql::ComparisonOperator)cri.op2, cri.val1, _database);

        } else if (!cri.val1.isNull() && !cri.val2.isNull()) {
            sqlString = criteriaToString(name, cri.varType, (TSql::ComparisonOperator)cri.op1, cri.val1, cri.val2, _database);

        } else {
            switch (cri.op1) {
            case TSql::Equal:
            case TSql::NotEqual:
            case TSql::LessThan:
            case TSql::GreaterThan:
            case TSql::LessEqual:
            case TSql::GreaterEqual:
                sqlString += name + TSql::formatArg(cri.op1, TSql::formatOperand(cri.val1, cri.varType, _database));
                break;

            case TSql::Like:
            case TSql::NotLike:
            case TSql::ILike:
            case TSql::NotILike:
                // The pattern is a string regardless of the type of the column
                sqlString += name + TSql::formatArg(cri.op1, TSqlQuery::formatValue(cri.val1, QMetaType(QMetaType::QString), _database));
                break;

            case TSql::In:
            case TSql::NotIn: {
                auto inclause = [&](const QList<QVariant> &lst, int pos, int length) {
                    QString str;
                    length = std::min(length, (int)lst.count() - pos);
                    for (int i = 0; i < length; i++) {
                        str.append(TSql::formatOperand(lst[pos + i], cri.varType, _database)).append(',');
                    }
                    str.chop(1);
                    return str;
                };

                constexpr int LIMIT_WORDS_IN_CLAUSE = 1000;

                if (!isList(cri.val1)) {
                    sqlString = TSql::invalidCondition(name, cri.op1);
                    break;
                }

                const QList<QVariant> lst = cri.val1.toList();
                if (lst.isEmpty()) {
                    sqlString = TSql::constantCondition(cri.op1 == TSql::NotIn);
                    break;
                }

                if (lst.count() <= LIMIT_WORDS_IN_CLAUSE || _database.driver()->dbmsType() == QSqlDriver::MySqlServer) {
                    QString str = inclause(lst, 0, lst.count());
                    sqlString += name;
                    sqlString += TSql::formatArg(cri.op1, str);
                } else {
                    // x IN (..) OR x IN (..),  x NOT IN (..) AND x NOT IN (..)
                    const QString separator = (cri.op1 == TSql::In) ? QStringLiteral(" OR ") : QStringLiteral(" AND ");
                    QString clause;
                    for (int pos = 0; pos < lst.count(); pos += LIMIT_WORDS_IN_CLAUSE) {
                        QString str = inclause(lst, pos, LIMIT_WORDS_IN_CLAUSE);
                        if (pos > 0) {
                            clause += separator;
                        }
                        clause += name;
                        clause += TSql::formatArg(cri.op1, str);
                    }

                    sqlString += QLatin1Char('(');
                    sqlString += clause;
                    sqlString += QLatin1Char(')');
                }
                break;
            }

            case TSql::LikeEscape:
            case TSql::NotLikeEscape:
            case TSql::ILikeEscape:
            case TSql::NotILikeEscape:
            case TSql::Between:
            case TSql::NotBetween: {
                QList<QVariant> lst = cri.val1.toList();
                if (lst.count() == 2) {
                    sqlString = criteriaToString(name, cri.varType, (TSql::ComparisonOperator)cri.op1, lst[0], lst[1], _database);
                } else {
                    sqlString = TSql::invalidCondition(name, cri.op1);
                }
                break;
            }

            case TSql::IsNull:
            case TSql::IsNotNull:
                sqlString += name;
                sqlString += TSql::formatArg(cri.op1);
                break;

            case TSql::IsEmpty:
            case TSql::IsNotEmpty:
                sqlString += TSql::formatArg(cri.op1, name);
                break;

            default:
                sqlString = TSql::invalidCondition(name, cri.op1);
                break;
            }
        }

    } else {
        tSystemError("Logic error [{}:{}]", __FILE__, __LINE__);
    }
    return sqlString;
}


template <class T>
inline QString TCriteriaConverter<T>::getPropertyName(const QMetaObject *metaObject, int property, const QSqlDriver *driver, const QString &aliasTableName)
{
    if (property < 0) {
        return QString();
    }

    QString name = (metaObject) ? metaObject->property(metaObject->propertyOffset() + property).name() : QString();
    if (name.isEmpty()) {
        return name;
    }

    name = TSqlQuery::escapeIdentifier(name, QSqlDriver::FieldName, driver);
    if (!aliasTableName.isEmpty()) {
        name = aliasTableName + QLatin1Char('.') + name;
    }
    return name;
}


template <class T>
inline QString TCriteriaConverter<T>::propertyName(int property, const QSqlDriver *driver, const QString &aliasTableName) const
{
    return getPropertyName(_obj.metaObject(), property, driver, aliasTableName);
}


template <class T>
inline QString TCriteriaConverter<T>::getPropertyName(int property, const QSqlDriver *driver, const QString &aliasTableName)
{
    return getPropertyName(T().metaObject(), property, driver, aliasTableName);
}

template <class T>
inline QMetaType TCriteriaConverter<T>::variantType(int property) const
{
    const QMetaObject *metaObject = _obj.metaObject();
    return (metaObject) ? metaObject->property(metaObject->propertyOffset() + property).metaType() : QMetaType(QMetaType::UnknownType);
}

template <class T>
inline QString TCriteriaConverter<T>::criteriaToString(const QString &propertyName, const QMetaType &varType, TSql::ComparisonOperator op, const QVariant &val1, const QVariant &val2, const QSqlDatabase &database)
{
    QString sqlString;

    switch (op) {
    case TSql::LikeEscape:
    case TSql::NotLikeEscape:
    case TSql::ILikeEscape:
    case TSql::NotILikeEscape: {
        const QMetaType stringType(QMetaType::QString);
        sqlString = QLatin1Char('(');
        sqlString += propertyName;
        sqlString += TSql::formatArg(op, TSqlQuery::formatValue(val1, stringType, database), TSqlQuery::formatValue(val2, stringType, database));
        sqlString += QLatin1Char(')');
        break;
    }

    case TSql::Between:
    case TSql::NotBetween:
        if (TSqlQuery::isFormattable(val1, varType) && TSqlQuery::isFormattable(val2, varType) && !val1.isNull() && !val2.isNull()) {
            sqlString = QLatin1Char('(');
            sqlString += propertyName;
            sqlString += TSql::formatArg(op, TSql::formatOperand(val1, varType, database), TSql::formatOperand(val2, varType, database));
            sqlString += QLatin1Char(')');
        } else {
            // "x NOT BETWEEN NULL AND 1" could be true
            sqlString = TSql::invalidCondition(propertyName, op);
        }
        break;

    default:
        sqlString = TSql::invalidCondition(propertyName, op);
        break;
    }
    return sqlString;
}

template <class T>
inline QString TCriteriaConverter<T>::criteriaToString(const QString &propertyName, const QMetaType &varType, TSql::ComparisonOperator op1, TSql::ComparisonOperator op2, const QVariant &val, const QSqlDatabase &database)
{
    QString sqlString;
    if ((op2 != TSql::Any && op2 != TSql::All) || !isList(val)) {
        return TSql::invalidCondition(propertyName, op2);
    }

    const QList<QVariant> lst = val.toList();
    if (lst.isEmpty()) {
        return TSql::constantCondition(op2 == TSql::All);
    }

    QString str;
    for (auto &v : lst) {
        str.append(TSql::formatOperand(v, varType, database)).append(',');
    }
    str.chop(1);
    sqlString += propertyName;
    sqlString += TSql::formatArg(op1, TSql::formatArg(op2, str));
    return sqlString;
}


template <class T>
inline bool TCriteriaConverter<T>::isList(const QVariant &val)
{
    // A string could be converted to the list of the characters
    const int type = val.typeId();
    return type != QMetaType::QString && type != QMetaType::QByteArray && val.canConvert<QVariantList>();
}


template <class T>
inline QString TCriteriaConverter<T>::concat(const QString &s1, TCriteria::LogicalOperator op, const QString &s2)
{
    if (op == TCriteria::None || (s2.isEmpty() && op != TCriteria::Not)) {
        return s1;
    }
    if (s1.isEmpty() && op != TCriteria::Not) {
        return s2;
    }

    QString string;
    switch (op) {
    case TCriteria::And:
        string = s1 + " AND " + s2;
        break;

    case TCriteria::Or:
        string = QLatin1Char('(') + s1 + QLatin1String(" OR ") + s2 + QLatin1Char(')');
        break;

    case TCriteria::Not:
        if (!s1.isEmpty()) {
            string = QLatin1String("(NOT (") + s1 + QLatin1String("))");
        }
        break;

    default:
        tSystemError("Logic error [{}:{}]", __FILE__, __LINE__);
        break;
    }

    return string;
}

