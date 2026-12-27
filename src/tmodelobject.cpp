/* Copyright (c) 2013-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QMetaProperty>
#include <TModelObject>

/*!
  \class TModelObject
  \brief The TModelObject class is the abstract base class of objects that hold the
  data of a model.
  \sa TSqlObject, TMongoObject
*/

/*!
  Returns the map of the properties. The keys are the names of the fields in the
  data storage.
*/
QVariantMap TModelObject::toVariantMap() const
{
    QVariantMap ret;
    const QMetaObject *metaObj = metaObject();
    for (int i = metaObj->propertyOffset(); i < metaObj->propertyCount(); ++i) {
        const char *propName = metaObj->property(i).name();
        QString n(propName);
        if (!n.isEmpty()) {
            ret.insert(n, QObject::property(propName));
        }
    }
    return ret;
}

/*!
  Sets the \a values to the properties of the object. Unknown keys are ignored.
*/
void TModelObject::setProperties(const QVariantMap &values)
{
    const QMetaObject *metaObj = metaObject();
    for (int i = metaObj->propertyOffset(); i < metaObj->propertyCount(); ++i) {
        const char *n = metaObj->property(i).name();
        QLatin1String key(n);
        if (values.contains(key)) {
            QObject::setProperty(n, values[key]);
        }
    }
}

/*!
  Clears the contents of the object.
*/
void TModelObject::clear()
{
}

/*!
  Returns a list of the property names.
*/
QStringList TModelObject::propertyNames() const
{
    QStringList ret;
    const QMetaObject *metaObj = metaObject();
    for (int i = metaObj->propertyOffset(); i < metaObj->propertyCount(); ++i) {
        const char *propName = metaObj->property(i).name();
        ret << QLatin1String(propName);
    }
    return ret;
}

/*!
  \fn TModelObject::TModelObject()
  Constructor.
*/

/*!
  \fn bool TModelObject::isNull() const
  Must be implemented to return true if the object isn't associated with data in
  the data storage.
*/

/*!
  \fn bool TModelObject::create()
  Must be implemented to create new data in the data storage.
*/

/*!
  \fn bool TModelObject::update()
  Must be implemented to update the data in the data storage.
*/

/*!
  \fn bool TModelObject::save()
  Must be implemented to create or update the data in the data storage.
*/

/*!
  \fn bool TModelObject::remove()
  Must be implemented to remove the data from the data storage.
*/
