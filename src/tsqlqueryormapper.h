#pragma once
#include <QList>
#include <QtSql>
#include <TCriteriaConverter>
#include <TSqlQuery>
#include <TSystemGlobal>


template <class T>
class TSqlQueryORMapper : public TSqlQuery {
public:
    TSqlQueryORMapper(int databaseId = 0);

    TSqlQueryORMapper<T> &prepare(const QString &query);
    bool load(const QString &filename);
    TSqlQueryORMapper<T> &bind(const QString &placeholder, const QVariant &val);
    TSqlQueryORMapper<T> &bind(int pos, const QVariant &val);
    TSqlQueryORMapper<T> &addBind(const QVariant &val);
    bool exec(const QString &query);
    bool exec();
    T execFirst(const QString &query);
    T execFirst();
    int numRowsAffected() const;
    int size() const;
    bool next();
    T value() const;
    QString fieldName(int index) const;

    class ConstIterator;
    /*!
      Returns an iterator to the first object of the result.
    */
    inline ConstIterator begin() { return ConstIterator(this, 0); }
    /*!
      Returns an iterator to the end of the result. This requires that size() is
      supported by the database.
    */
    inline ConstIterator end() { return ConstIterator(this, size()); }

    /*!
      The ConstIterator class is a const iterator for the objects of the result. It
      is used by the range-based for loop.
    */
    class ConstIterator {
    public:
        TSqlQueryORMapper<T> *m {nullptr};
        int it {0};

        inline ConstIterator() { }
        inline ConstIterator(const ConstIterator &o) :
            m(o.m), it(o.it) { }
        inline ConstIterator &operator=(const ConstIterator &o)
        {
            m = o.m;
            it = o.it;
            return *this;
        }
        inline const T operator*() const
        {
            if (it == 0)
                m->first();
            return m->value();
        }
        inline bool operator==(const ConstIterator &o) const { return m == o.m && it == o.it; }
        inline bool operator!=(const ConstIterator &o) const { return m != o.m || it != o.it; }
        inline ConstIterator &operator++()
        {
            it = qMin(it + 1, m->size());
            m->next();
            return *this;
        }

    private:
        inline ConstIterator(TSqlQueryORMapper<T> *mapper, int i) :
            m(mapper), it(i) { }
        friend class TSqlQueryORMapper;
    };
};


/*!
  Constructs a mapper for the database \a databaseId.
*/
template <class T>
inline TSqlQueryORMapper<T>::TSqlQueryORMapper(int databaseId) :
    TSqlQuery(databaseId)
{
}


/*!
  Prepares the SQL statement \a query, which retrieves the columns of the class
  \a T, and returns a reference to this object.
  \sa TSqlQuery::prepare()
*/
template <class T>
inline TSqlQueryORMapper<T> &TSqlQueryORMapper<T>::prepare(const QString &query)
{
    TSqlQuery::prepare(query);
    return *this;
}


/*!
  Loads a SQL statement from the file \a filename and prepares it.
  \sa TSqlQuery::load()
*/
template <class T>
inline bool TSqlQueryORMapper<T>::load(const QString &filename)
{
    return TSqlQuery::load(filename);
}


/*!
  Binds the value \a val to the \a placeholder and returns a reference to this
  object.
  \sa TSqlQuery::bind()
*/
template <class T>
inline TSqlQueryORMapper<T> &TSqlQueryORMapper<T>::bind(const QString &placeholder, const QVariant &val)
{
    TSqlQuery::bind(placeholder, val);
    return *this;
}


/*!
  Binds the value \a val to the placeholder at the position \a pos and returns a
  reference to this object.
  \sa TSqlQuery::bind()
*/
template <class T>
inline TSqlQueryORMapper<T> &TSqlQueryORMapper<T>::bind(int pos, const QVariant &val)
{
    TSqlQuery::bind(pos, val);
    return *this;
}


/*!
  Binds the value \a val to the next placeholder and returns a reference to this
  object.
  \sa TSqlQuery::addBind()
*/
template <class T>
inline TSqlQueryORMapper<T> &TSqlQueryORMapper<T>::addBind(const QVariant &val)
{
    TSqlQuery::addBind(val);
    return *this;
}


/*!
  Executes the SQL statement \a query. Returns true if successful; otherwise
  returns false.
*/
template <class T>
inline bool TSqlQueryORMapper<T>::exec(const QString &query)
{
    return TSqlQuery::exec(query);
}


/*!
  Executes the prepared SQL statement. Returns true if successful; otherwise
  returns false.
*/
template <class T>
inline bool TSqlQueryORMapper<T>::exec()
{
    return TSqlQuery::exec();
}


/*!
  Executes the SQL statement \a query and returns the first object. If there is no
  row or an error occurs, a null object is returned.
*/
template <class T>
inline T TSqlQueryORMapper<T>::execFirst(const QString &query)
{
    return (exec(query) && next()) ? value() : T();
}


/*!
  Executes the prepared SQL statement and returns the first object. If there is no
  row or an error occurs, a null object is returned.
*/
template <class T>
inline T TSqlQueryORMapper<T>::execFirst()
{
    return (exec() && next()) ? value() : T();
}


/*!
  Returns the number of the rows affected by the statement.
  \sa TSqlQuery::numRowsAffected()
*/
template <class T>
inline int TSqlQueryORMapper<T>::numRowsAffected() const
{
    return TSqlQuery::numRowsAffected();
}


/*!
  Returns the number of the rows of the result, or -1 if it can't be determined.
  \sa TSqlQuery::size()
*/
template <class T>
inline int TSqlQueryORMapper<T>::size() const
{
    return TSqlQuery::size();
}


/*!
  Advances to the next record of the result. Returns true if there is one;
  otherwise returns false.
*/
template <class T>
inline bool TSqlQueryORMapper<T>::next()
{
    return TSqlQuery::next();
}


/*!
  Returns the object of the current record.
*/
template <class T>
inline T TSqlQueryORMapper<T>::value() const
{
    T rec;
    QSqlRecord r = record();
    rec.setRecord(r, lastError());
    return rec;
}


/*!
  Returns the name of the column at the property \a index of the class \a T. If
  there is no such property, an empty string is returned.
*/
template <class T>
inline QString TSqlQueryORMapper<T>::fieldName(int index) const
{
    return TCriteriaConverter<T>::getPropertyName(index, driver());
}

