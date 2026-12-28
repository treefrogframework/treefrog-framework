/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TAbstractModel>
#include <TModelObject>

/*!
  \class TAbstractModel
  \brief The TAbstractModel class is the abstract base class of models.

  The classes of models are generated from the tables of the database by the
  command tspawn. A model has the getters and the setters of the properties, and
  the static functions to create or get models. Add business logic to them.

  \code
  // $ tspawn model blog
  Blog blog = Blog::create("Title", "Body");   // INSERT
  Blog blog2 = Blog::get(10);                  // SELECT by the primary key
  if (!blog2.isNull()) {
      blog2.setTitle("New title");
      blog2.save();                            // UPDATE
  }
  QList<Blog> list = Blog::getAll();
  \endcode

  The names of the properties are lowerCamelCase, e.g. createdAt for the column
  created_at. To retrieve models with conditions, use tfGetModelListByCriteria().
  \sa TSqlObject, TMongoObject, TSqlORMapper
*/

/*!
  Returns true if this model isn't associated with data in the data storage, e.g.
  if the data to get wasn't found; otherwise returns false.
*/
bool TAbstractModel::isNull() const
{
    return modelData()->isNull();
}

/*!
  Returns true if this model hasn't been created in the data storage; otherwise
  returns false. Equivalent to isNull().
*/
bool TAbstractModel::isNew() const
{
    return modelData()->isNull();
}

/*!
  Returns true if this model has been created in the data storage; otherwise
  returns false.
*/
bool TAbstractModel::isSaved() const
{
    return !modelData()->isNull();
}

/*!
  Creates this model in the data storage as new data. Returns true if successful;
  otherwise returns false.
*/
bool TAbstractModel::create()
{
    return modelData()->create();
}

/*!
  Saves this model to the data storage. If it exists there, it is updated;
  otherwise it is created. Returns true if successful; otherwise returns false.
  \sa create(), update()
*/
bool TAbstractModel::save()
{
    return modelData()->save();
}

/*!
  Updates the data in the data storage with this model. Returns true if successful;
  otherwise returns false. If the table has the column lock_revision and the data
  has been updated by another transaction, SqlException is thrown.
  \sa TSqlObject::update()
*/
bool TAbstractModel::update()
{
    return modelData()->update();
}

/*!
  Removes the data of this model from the data storage. Returns true if successful;
  otherwise returns false.
  \sa TSqlObject::remove()
*/
bool TAbstractModel::remove()
{
    return modelData()->remove();
}

/*!
  Returns the map of the properties. The keys are the names in lowerCamelCase. If
  \a properties is specified, only these properties are contained.

  \code
  QVariantMap map = blog.toVariantMap({"id", "title"});
  \endcode
  \sa toJsonObject(), setProperties()
*/
QVariantMap TAbstractModel::toVariantMap(const QStringList &properties) const
{
    QVariantMap ret;

    const QVariantMap map = modelData()->toVariantMap();
    for (auto it = map.begin(); it != map.end(); ++it) {
        auto name = fieldNameToVariableName(it.key());
        if (properties.isEmpty() || properties.contains(name)) {
            ret.insert(name, it.value());
        }
    }
    return ret;
}

/*!
  Sets the \a properties to this model. The keys must be the names in
  lowerCamelCase; unknown keys are ignored. This doesn't save the model.

  \code
  blog.setProperties(request().formItems("blog"));
  blog.save();
  \endcode

  If the map is given by users, all of the contained properties are overwritten;
  remove the ones that they must not change in advance.
*/
void TAbstractModel::setProperties(const QVariantMap &properties)
{
    // Creates a map of the original property name and the converted name
    const QStringList moprops = modelData()->propertyNames();
    QMap<QString, QString> mopropMap;
    for (auto &orig : moprops) {
        mopropMap.insert(fieldNameToVariableName(orig), orig);
    }

    QVariantMap props;
    for (auto it = properties.begin(); it != properties.end(); ++it) {
        const QString &p = mopropMap[it.key()];
        if (!p.isEmpty()) {
            props.insert(p, it.value());
        }
    }

    modelData()->setProperties(props);
}


/*!
  Returns the name of the field of the data storage for the property \a name, e.g.
  "created_at" for "createdAt". If there is no such property, an empty string is
  returned.
*/
QString TAbstractModel::variableNameToFieldName(const QString &name) const
{
    for (auto &prop : modelData()->propertyNames()) {
        if (fieldNameToVariableName(prop) == name) {
            return prop;
        }
    }
    return QString();
}


/*!
  Returns the name of the property for the field \a name of the data storage, e.g.
  "createdAt" for "created_at".
*/
QString TAbstractModel::fieldNameToVariableName(const QString &name)
{
    QString ret;
    bool existsLower = false;
    bool existsUnders = name.contains('_');
    const QLatin1Char Underscore('_');

    ret.reserve(name.length());

    for (int i = 0; i < name.length(); ++i) {
        const QChar &c = name[i];
        if (c == Underscore) {
            if (i > 0 && i + 1 < name.length()) {
                ret += name[++i].toUpper();
            }
        } else {
            if (!existsLower && c.isLower()) {
                existsLower = true;
            }
            ret += (existsLower && !existsUnders) ? c : c.toLower();
        }
    }
    return ret;
}

/*!
  Returns the JSON object of the properties. If \a properties is specified, only
  these properties are contained.
  \sa toVariantMap(), tfConvertToJsonArray()
*/
QJsonObject TAbstractModel::toJsonObject(const QStringList &properties) const
{
    return QJsonObject::fromVariantMap(toVariantMap(properties));
}

/*!
  This is an overloaded function.
*/
void TAbstractModel::setProperties(const QJsonObject &properties)
{
    setProperties(properties.toVariantMap());
}

/*!
  This is an overloaded function. The document must contain a JSON object.
*/
void TAbstractModel::setProperties(const QJsonDocument &properties)
{
    setProperties(properties.object().toVariantMap());
}


/*!
  Returns the CBOR map of the properties. If \a properties is specified, only these
  properties are contained.
  \sa toVariantMap(), tfConvertToCborArray()
*/
QCborMap TAbstractModel::toCborMap(const QStringList &properties) const
{
    return QCborMap::fromVariantMap(toVariantMap(properties));
}



/*!
  \fn virtual TModelObject *TAbstractModel::modelData()

  This function is reimplemented in subclasses to return a pointer
  to the data stored in the model object.
*/


/*!
  \fn virtual const TModelObject *TAbstractModel::modelData() const

  This function is reimplemented in subclasses to return a pointer
  to the data stored in the model object.
*/
