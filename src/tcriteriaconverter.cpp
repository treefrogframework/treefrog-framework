/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QMap>
#include <TCriteriaConverter>

/*!
 * \class TCriteriaConverter<>
 * \brief The TCriteriaConverter class is a template class that converts
 * TCriteria objects to SQL strings.
 * This class is for internal use only.
 * \sa TCriteria
 */

const QMap<int, QString> formatHash = {
    {TSql::Equal, "=%1"},
    {TSql::NotEqual, "<>%1"},
    {TSql::LessThan, "<%1"},
    {TSql::GreaterThan, ">%1"},
    {TSql::LessEqual, "<=%1"},
    {TSql::GreaterEqual, ">=%1"},
    {TSql::IsNull, " IS NULL"},
    {TSql::IsEmpty, "(%1 IS NULL OR %1='')"},
    {TSql::IsNotNull, " IS NOT NULL"},
    {TSql::IsNotEmpty, "%1 IS NOT NULL AND %1<>''"},
    {TSql::Like, " LIKE %1"},
    {TSql::NotLike, " NOT LIKE %1"},
    {TSql::LikeEscape, " LIKE %1 ESCAPE %2"},
    {TSql::NotLikeEscape, " NOT LIKE %1 ESCAPE %2"},
    {TSql::ILike, " ILIKE %1"},
    {TSql::NotILike, " NOT ILIKE %1"},
    {TSql::ILikeEscape, " ILIKE %1 ESCAPE %2"},
    {TSql::NotILikeEscape, " NOT ILIKE %1 ESCAPE %2"},
    {TSql::In, " IN (%1)"},
    {TSql::NotIn, " NOT IN (%1)"},
    {TSql::Between, " BETWEEN %1 AND %2"},
    {TSql::NotBetween, " NOT BETWEEN %1 AND %2"},
    {TSql::Any, "ANY (%1)"},
    {TSql::All, "ALL (%1)"},
};

// Neither true nor false, so an invalid condition matches no row even if it's negated
constexpr auto INVALID_CONDITION = "1=NULL";


QString TSql::formatArg(int op)
{
    return formatHash.value(op);
}


QString TSql::formatArg(int op, const QString &a)
{
    return formatHash.value(op).arg(a);
}


QString TSql::formatArg(int op, const QString &a1, const QString &a2)
{
    return formatHash.value(op).arg(a1, a2);
}


/*!
  Returns the string of the value \a val that is compared with a column of the
  \a type. If the column is a number or a date and the value isn't, returns NULL, with which
  the comparison matches no row.
*/
QString TSql::formatOperand(const QVariant &val, const QMetaType &type, const QSqlDatabase &database)
{
    if (!TSqlQuery::isFormattable(val, type)) {
        Tf::warn("Invalid criteria, the value can't be converted to the type of the column. value:{} column:{}", val.typeName(), type.name());
        return QStringLiteral("NULL");
    }
    return TSqlQuery::formatValue(val, type, database);
}


/*!
  Returns a condition that is always true or false, for an empty list.
*/
QString TSql::constantCondition(bool value)
{
    return value ? QStringLiteral("1=1") : QStringLiteral("1=0");
}


/*!
  Outputs a warning and returns a condition that matches no row, even if it's
  negated. An invalid condition must not be ignored, because all rows could be
  updated or deleted.
*/
QString TSql::invalidCondition(const QString &name, int op)
{
    Tf::warn("Invalid criteria, which matches no row. column:{} operator:{}", name, op);
    return QLatin1String(INVALID_CONDITION);
}
