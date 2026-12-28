/* Copyright (c) 2016-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <QJSValueIterator>
#include <TJSInstance>

/*!
  \class TJSInstance
  \brief The TJSInstance class represents an instance of a JavaScript object.

  \code
  TJSInstance obj = TJSLoader("Calculator").loadAsConstructor();
  int sum = obj.call("add", QJSValue(3)).toInt();
  \endcode
  \sa TJSLoader::loadAsConstructor(), https://doc.qt.io/qt-6/qjsvalue.html
*/


/*!
  Constructs an undefined value.
*/
TJSInstance::TJSInstance() :
    QJSValue()
{
}


/*!
  Copy constructor.
*/
TJSInstance::TJSInstance(const TJSInstance &other) :
    QJSValue(other)
{
}


/*!
  Constructs an instance from the value \a other.
*/
TJSInstance::TJSInstance(const QJSValue &other) :
    QJSValue(other)
{
}


/*!
  Destructor.
*/
TJSInstance::~TJSInstance()
{
}


/*!
  Calls the \a method of the instance with the argument \a arg and returns the
  result.
*/
QJSValue TJSInstance::call(const QString &method, const QJSValue &arg)
{
    QJSValueList args = {arg};
    return call(method, args);
}


/*!
  Calls the \a method of the instance with the arguments \a args and returns the
  result.
*/
QJSValue TJSInstance::call(const QString &method, const QJSValueList &args)
{
    if (isError()) {
        tSystemError("Uncaught exception at line {} : {}", property("lineNumber").toInt(),
            toString());
        return QJSValue();
    }

    auto meth = property(method);
    return (meth.isError()) ? meth : meth.callWithInstance(*dynamic_cast<QJSValue *>(this), args);
}
