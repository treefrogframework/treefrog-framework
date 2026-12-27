#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QVariantMap>


/*!
  Converts the list of the \a models to a JSON array. The class T must have a
  toVariantMap() function, as the subclasses of TAbstractModel do.

  \code
  renderJson(tfModelListToJsonArray(Blog::getAll()));
  \endcode
  \sa TAbstractController, TActionController::renderJson()
*/
template <class T>
inline QJsonArray tfModelListToJsonArray(const QList<T> &models)
{
    QJsonArray array;

    for (auto &mdl : models) {
        array.append(QJsonValue(QJsonObject::fromVariantMap(mdl.toVariantMap())));
    }
    return array;
}

