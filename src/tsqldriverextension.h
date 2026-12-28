#pragma once
#include <QString>
#include <TGlobal>

class QSqlRecord;


class T_CORE_EXPORT TSqlDriverExtension {
public:
    virtual ~TSqlDriverExtension() { }
    virtual QString key() const = 0;
    virtual bool isUpsertSupported() const { return false; }
    virtual QString upsertStatement(const QString &tableName, const QSqlRecord &recordToInsert,
        const QSqlRecord &recordToUpdate, const QString &pkField, const QString &lockRevisionField) const;
    virtual bool isPreparedStatementSupported() const { return false; }
    // Returns the statement to prepare the query, or an empty string if it is already prepared on
    // the connection. The name of the prepared statement is set to statementName.
    virtual QString prepareStatement(const QString &query, QString &statementName) const;
    virtual void discardStatement(const QString &) const { }  // Forgets the query failed to be prepared
    // Returns the statement to execute the prepared statement of the name
    virtual QString executeStatement(const QString &statementName, const QVariantList &values) const;
};


inline QString TSqlDriverExtension::prepareStatement(const QString &query, QString &statementName) const
{
    Q_UNUSED(query);
    Q_UNUSED(statementName);
    return QString();
}


inline QString TSqlDriverExtension::executeStatement(const QString &statementName, const QVariantList &values) const
{
    Q_UNUSED(statementName);
    Q_UNUSED(values);
    return QString();
}


inline QString TSqlDriverExtension::upsertStatement(const QString &tableName, const QSqlRecord &recordToInsert,
    const QSqlRecord &recordToUpdate, const QString &pkField, const QString &lockRevisionField) const
{
    Q_UNUSED(tableName);
    Q_UNUSED(recordToInsert);
    Q_UNUSED(recordToUpdate);
    Q_UNUSED(pkField);
    Q_UNUSED(lockRevisionField);
    return QString();
}

