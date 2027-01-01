/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "modelgenerator.h"
#include "filewriter.h"
#include "global.h"
#include "mongoobjgenerator.h"
#include "projectfilegenerator.h"
#include "sqlobjgenerator.h"
#include "util.h"
#include <tfnamespace.h>

constexpr auto USER_VIRTUAL_METHOD = "identityKey";
constexpr auto LOCK_REVISION_FIELD = "lockRevision";


constexpr auto MODEL_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include <QStringList>
#include <QDateTime>
#include <QVariant>
#include <QSharedDataPointer>
#include <TGlobal>
#include <TAbstractModel>

class TModelObject;
class %model%Object;
%7%

class T_MODEL_EXPORT %model% : public TAbstractModel {
public:
    %model%();
    %model%(const %model% &other);
    %model%(const %model%Object &object);
    ~%model%();

%setgetDecl%    %model% &operator=(const %model% &other);

    bool create() override { return TAbstractModel::create(); }
    bool update() override { return TAbstractModel::update(); }
%upsertDecl%    bool save()   override { return TAbstractModel::save(); }
    bool remove() override { return TAbstractModel::remove(); }

    static %model% create(%4%);
    static %model% create(const QVariantMap &values);
    static %model% get(%5%);
%6%    static int count();
    static QList<%model%> getAll();
%8%
private:
    QSharedDataPointer<%model%Object> d;

    TModelObject *modelData() override;
    const TModelObject *modelData() const override;
    friend T_MODEL_EXPORT QDataStream &operator<<(QDataStream &ds, const %model% &model);
    friend T_MODEL_EXPORT QDataStream &operator>>(QDataStream &ds, %model% &model);
};

Q_DECLARE_METATYPE(%model%)
Q_DECLARE_METATYPE(QList<%model%>)

)";

constexpr auto MODEL_IMPL_TEMPLATE = R"(
#include <TreeFrogModel>
#include "%inc%.h"
#include "%objdir%%inc%object.h"


%model%::%model%() :
    TAbstractModel(),
    d(new %model%Object())
{
    // set the initial parameters
}

%model%::%model%(const %model% &other) :
    TAbstractModel(),
    d(other.d)
{ }

%model%::%model%(const %model%Object &object) :
    TAbstractModel(),
    d(new %model%Object(object))
{ }

%model%::~%model%()
{
    // If the reference count becomes 0,
    // the shared data object '%model%Object' is deleted.
}

%4%%model% &%model%::operator=(const %model% &other)
{
    d = other.d;  // increments the reference count of the data
    return *this;
}

%upsertImpl%%model% %model%::create(%5%)
{
%6%}

%model% %model%::create(const QVariantMap &values)
{
    %model% model;
    model.setProperties(values);
    if (!model.d->create()) {
        model.d->clear();
    }
    return model;
}

%model% %model%::get(%7%)
{
%8%}

%10%int %model%::count()
{
    %13%<%model%Object> mapper;
    return mapper.findCount();
}

QList<%model%> %model%::getAll()
{
    return tfGetModelListBy%11%Criteria<%model%, %model%Object>(TCriteria());
}

%12%TModelObject *%model%::modelData()
{
    return d.data();
}

const TModelObject *%model%::modelData() const
{
    return d.data();
}

QDataStream &operator<<(QDataStream &ds, const %model% &model)
{
    auto varmap = model.toVariantMap();
    ds << varmap;
    return ds;
}

QDataStream &operator>>(QDataStream &ds, %model% &model)
{
    QVariantMap varmap;
    ds >> varmap;
    model.setProperties(varmap);
    return ds;
}
)";

constexpr auto USER_MODEL_HEADER_FILE_TEMPLATE = R"(
#pragma once
#include <QStringList>
#include <QDateTime>
#include <QVariant>
#include <QSharedDataPointer>
#include <TGlobal>
#include <TAbstractUser>
#include <TAbstractModel>

class TModelObject;
class %model%Object;
%7%

class T_MODEL_EXPORT %model% : public TAbstractUser, public TAbstractModel {
public:
    %model%();
    %model%(const %model% &other);
    %model%(const %model%Object &object);
    ~%model%();

%setgetDecl%%11%    %model% &operator=(const %model% &other);

    bool create() { return TAbstractModel::create(); }
    bool update() { return TAbstractModel::update(); }
%upsertDecl%    bool save()   { return TAbstractModel::save(); }
    bool remove() { return TAbstractModel::remove(); }

    static %model% authenticate(const QString &%9%, const QString &%10%);
    static %model% create(%4%);
    static %model% create(const QVariantMap &values);
    static %model% get(%5%);
%6%    static int count();
    static QList<%model%> getAll();
%8%
private:
    QSharedDataPointer<%model%Object> d;

    TModelObject *modelData();
    const TModelObject *modelData() const;
    friend QDataStream &operator<<(QDataStream &ds, const %model% &model);
    friend QDataStream &operator>>(QDataStream &ds, %model% &model);
};

Q_DECLARE_METATYPE(%model%)
Q_DECLARE_METATYPE(QList<%model%>)

)";

constexpr auto USER_MODEL_IMPL_TEMPLATE = R"(
#include <TreeFrogModel>
#include "%inc%.h"
#include "%objdir%%inc%object.h"


%model%::%model%() :
    TAbstractUser(),
    TAbstractModel(),
    d(new %model%Object())
{
    // set the initial parameters
}

%model%::%model%(const %model% &other) :
    TAbstractUser(),
    TAbstractModel(),
    d(other.d)
{ }

%model%::%model%(const %model%Object &object) :
    TAbstractUser(),
    TAbstractModel(),
    d(new %model%Object(object))
{ }


%model%::~%model%()
{
    // If the reference count becomes 0,
    // the shared data object '%model%Object' is deleted.
}

%4%%model% &%model%::operator=(const %model% &other)
{
    d = other.d;  // increments the reference count of the data
    return *this;
}

%upsertImpl%%model% %model%::authenticate(const QString &%14%, const QString &%15%)
{
    if (%14%.isEmpty() || %15%.isEmpty())
        return %model%();

    %13%<%model%Object> mapper;
    %model%Object obj = mapper.findFirst(TCriteria(%model%Object::%16%, %14%));
    if (obj.isNull() || obj.%17% != %15%) {
        obj.clear();
    }
    return %model%(obj);
}

%model% %model%::create(%5%)
{
%6%}

%model% %model%::create(const QVariantMap &values)
{
    %model% model;
    model.setProperties(values);
    if (!model.d->create()) {
        model.d->clear();
    }
    return model;
}

%model% %model%::get(%7%)
{
%8%}

%10%int %model%::count()
{
    %13%<%model%Object> mapper;
    return mapper.findCount();
}

QList<%model%> %model%::getAll()
{
    return tfGetModelListBy%11%Criteria<%model%, %model%Object>();
}

%12%TModelObject *%model%::modelData()
{
    return d.data();
}

const TModelObject *%model%::modelData() const
{
    return d.data();
}

QDataStream &operator<<(QDataStream &ds, const %model% &model)
{
    auto varmap = model.toVariantMap();
    ds << varmap;
    return ds;
}

QDataStream &operator>>(QDataStream &ds, %model% &model)
{
    QVariantMap varmap;
    ds >> varmap;
    model.setProperties(varmap);
    return ds;
}
)";

constexpr auto MODEL_IMPL_GETALLJSON = R"(QJsonArray %model%::getAllJson(const QStringList &properties)
{
    return tfConvertToJsonArray(getAll(), properties);
}

)";

constexpr auto MODEL_IMPL_GETALLJSON_MONGO = R"(QJsonArray %model%::getAllJson(const QStringList &properties)
{
    return tfConvertToJsonArray(getAll(), properties);
}

)";


namespace {
const QStringList excludedSetter = {
    "created_at",
    "updated_at",
    "modified_at",
    "lock_revision",
    "createdAt",
    "updatedAt",
    "modifiedAt",
    LOCK_REVISION_FIELD,
};
}


inline QPair<QString, QString> pair(const char *first, const QString &second)
{
    return qMakePair(QString::fromUtf8(first), second);
}


ModelGenerator::ModelGenerator(ModelGenerator::ObjectType type, const QString &model, const QString &table, const QStringList &userModelFields) :
    _objectType(type),
    _tableName(table),
    _userFields(userModelFields)
{
    _modelName = (!model.isEmpty()) ? fieldNameToEnumName(model) : fieldNameToEnumName(table);
    switch (type) {
    case Sql:
        _objGen = new SqlObjGenerator(model, table);
        break;
    case Mongo:
        _objGen = new MongoObjGenerator(model);
        break;
    }
}


ModelGenerator::~ModelGenerator()
{
    delete _objGen;
}


bool ModelGenerator::generate(const QString &dstDir, bool userModel)
{
    QStringList files;

    // Generates model object class
    QString obj = _objGen->generate(dstDir);
    if (obj.isEmpty()) {
        return false;
    }
    files << obj;

    // Generates user-model
    if (userModel) {
        if (_userFields.count() == 2) {
            files << genUserModel(dstDir, _userFields.value(0), _userFields.value(1));
        } else if (_userFields.isEmpty()) {
            files << genUserModel(dstDir);
        } else {
            qCritical("invalid parameters");
            return false;
        }
    } else {
        files << genModel(dstDir);
    }

    // Generates a project file
    ProjectFileGenerator progen(QDir(dstDir).filePath("models.pro"));
    bool ret = progen.add(files);

#ifdef Q_OS_WIN
    if (ret) {
        // Deletes dummy models
        QStringList dummy = {"objects/_dummymodel.h", "objects/_dummymodel.cpp"};
        bool rmd = false;
        for (auto &f : dummy) {
            rmd |= ::remove(QDir(dstDir).filePath(f));
        }
        if (rmd) {
            progen.remove(dummy);
        }
    }
#endif

    return ret;
}


QStringList ModelGenerator::genModel(const QString &dstDir)
{
    QStringList ret;
    QDir dir(dstDir + "/objects");
    auto p = createModelParams();

    QString fileName = dir.filePath(_modelName.toLower() + ".h");
    gen(fileName, MODEL_HEADER_FILE_TEMPLATE, p.first);
    ret << QLatin1String("objects/") + QFileInfo(fileName).fileName();

    fileName = dir.filePath(_modelName.toLower() + ".cpp");
    gen(fileName, MODEL_IMPL_TEMPLATE, p.second);
    ret << QLatin1String("objects/") + QFileInfo(fileName).fileName();
    return ret;
}


QStringList ModelGenerator::genUserModel(const QString &dstDir, const QString &usernameField, const QString &passwordField)
{
    QStringList ret;
    QDir dir(dstDir + "/objects");
    auto p = createModelParams();
    QString fileName = dir.filePath(_modelName.toLower() + ".h");
    QString userVar = fieldNameToVariableName(usernameField);
    p.first << pair("9", userVar)
            << pair("10", fieldNameToVariableName(passwordField))
            << pair("11", QLatin1String("    QString ") + USER_VIRTUAL_METHOD + "() const { return " + userVar + "(); }\n");

    gen(fileName, USER_MODEL_HEADER_FILE_TEMPLATE, p.first);
    ret << QLatin1String("objects/") + QFileInfo(fileName).fileName();

    fileName = dir.filePath(_modelName.toLower() + ".cpp");
    p.second << pair("14", fieldNameToVariableName(usernameField))
             << pair("15", fieldNameToVariableName(passwordField))
             << pair("16", fieldNameToEnumName(usernameField))
             << pair("17", passwordField);
    gen(fileName, USER_MODEL_IMPL_TEMPLATE, p.second);
    ret << QLatin1String("objects/") + QFileInfo(fileName).fileName();
    return ret;
}


QPair<PlaceholderList, PlaceholderList> ModelGenerator::createModelParams()
{
    QString setgetDecl, setgetImpl, crtparams, getOptDecl, getOptImpl;
    QList<QPair<QString, QString>> writableFields;
    bool optlockMethod = false;
    FieldList fields = _objGen->fieldList();
    int pkidx = _objGen->primaryKeyIndex();
    int autoIndex = _objGen->autoValueIndex();
    QString autoFieldName = (autoIndex >= 0) ? fields[autoIndex].first : QString();
    QString mapperstr = (_objectType == Sql) ? "TSqlORMapper" : "TMongoODMapper";

    for (QListIterator<QPair<QString, QMetaType::Type>> it(fields); it.hasNext();) {
        const QPair<QString, QMetaType::Type> &p = it.next();
        QString var = fieldNameToVariableName(p.first);
        QString type = QString::fromLatin1(QMetaType(p.second).name());
        if (type.isEmpty())
            continue;

        // Getter method
        setgetDecl += QString("    %1 %2() const;\n").arg(type, var);
        setgetImpl += QString("%1 %2::%3() const\n{\n    return d->%4;\n}\n\n").arg(type, _modelName, var, p.first);

        if (!excludedSetter.contains(p.first, Qt::CaseInsensitive) && p.first != autoFieldName) {
            // Setter method
            QString str = fieldNameToEnumName(p.first);
            setgetDecl += QString("    void set%1(%2);\n").arg(str, createParam(p.second, p.first));
            setgetImpl += QString("void %1::set%2(%3)\n{\n    d->%4 = %5;\n}\n\n").arg(_modelName, str, createParam(p.second, p.first), p.first, var);

            // Appends to crtparams-string
            crtparams += createParam(p.second, p.first);
            crtparams += ", ";

            writableFields << QPair<QString, QString>(p.first, type);
        }

        if (var == LOCK_REVISION_FIELD) {
            optlockMethod = true;
        }
    }
    crtparams.chop(2);

    if (crtparams.isEmpty()) {
        crtparams += "const QString &";
    }

    // Creates parameters of get() method
    QString getparams;
    if (pkidx < 0) {
        getparams = crtparams;
    } else {
        const QPair<QString, QMetaType::Type> &pair = fields[pkidx];
        getparams = createParam(pair.second, pair.first);
    }

    // Creates a declaration and a implementation of 'get' method for optimistic lock
    if (pkidx >= 0 && optlockMethod) {
        const QPair<QString, QMetaType::Type> &pair = fields[pkidx];
        getOptDecl = QString("    static %1 get(%2, int lockRevision);\n").arg(_modelName, createParam(pair.second, pair.first));

        getOptImpl = QString("%1 %1::get(%2, int lockRevision)\n"
                             "{\n"
                             "    %5<%1Object> mapper;\n"
                             "    TCriteria cri;\n"
                             "    cri.add(%1Object::%3, %4);\n"
                             "    cri.add(%1Object::LockRevision, lockRevision);\n"
                             "    return %1(mapper.findFirst(cri));\n"
                             "}\n\n")
                         .arg(_modelName, createParam(pair.second, pair.first), fieldNameToEnumName(pair.first), fieldNameToVariableName(pair.first), mapperstr);
    }

    PlaceholderList headerList, implList;

    headerList << pair("model", _modelName)
               << pair("setgetDecl", setgetDecl)
               << pair("4", crtparams)
               << pair("5", getparams)
               << pair("6", getOptDecl);

    QString upsertDecl, upsertImpl;
    if (_objectType == Mongo) {
        upsertDecl = "    bool upsert(const QVariantMap &criteria);\n";
        upsertImpl = QString("bool %1::upsert(const QVariantMap &criteria)\n"
                             "{\n"
                             "    auto *obj = dynamic_cast<TMongoObject*>(modelData());\n"
                             "    return (obj) ? obj->upsert(criteria) : false;\n"
                             "}\n\n")
                         .arg(_modelName);
    }
    headerList << pair("upsertDecl", upsertDecl);
    implList << pair("upsertImpl", upsertImpl);

    // Creates a model implementation
    QString createImpl;
    createImpl += QString("    %1Object obj;\n").arg(_modelName);

    QListIterator<QPair<QString, QString>> fi(writableFields);
    while (fi.hasNext()) {
        const QPair<QString, QString> &p = fi.next();
        createImpl += QString("    obj.%1 = %2;\n").arg(p.first, fieldNameToVariableName(p.first));
    }
    createImpl += "    if (!obj.create()) {\n";
    createImpl += QString("        return %1();\n").arg(_modelName);
    createImpl += "    }\n";
    createImpl += QString("    return %1(obj);\n").arg(_modelName);

    // Creates a implementation of get() method
    QString getImpl;
    if (pkidx < 0) {
        // If no primary index exists
        getImpl += QString("    TCriteria cri;\n");
        fi.toFront();
        while (fi.hasNext()) {
            const QPair<QString, QString> &p = fi.next();
            getImpl += QString("    cri.add(%1Object::%2, %3);\n").arg(_modelName, fieldNameToEnumName(p.first), fieldNameToVariableName(p.first));
        }
    }

    getImpl += QString("    %1<%2Object> mapper;\n").arg(mapperstr, _modelName);
    getImpl += QString("    return %1(mapper.").arg(_modelName);

    if (pkidx < 0) {
        getImpl += "findFirst(cri));\n";
    } else {
        const QPair<QString, QMetaType::Type> &pair = fields[pkidx];
        getImpl += (_objectType == Sql) ? "findByPrimaryKey(" : "findByObjectId(";
        getImpl += fieldNameToVariableName(pair.first);
        getImpl += QString("));\n");
    }

    implList << pair("inc", _modelName.toLower())
             << pair("model", _modelName)
             << pair("4", setgetImpl)
             << pair("5", crtparams)
             << pair("6", createImpl)
             << pair("7", getparams)
             << pair("8", getImpl)
             << pair("10", getOptImpl)
             << pair("11", ((_objectType == Mongo) ? "Mongo" : ""));

    headerList << pair("7", "class QJsonArray;\n")
               << pair("8", "    static QJsonArray getAllJson(const QStringList &properties = QStringList());\n");

    switch (_objectType) {
    case Sql:
        implList << pair("12", replaceholder(MODEL_IMPL_GETALLJSON, pair("model", _modelName)));
        implList << pair("objdir", "sqlobjects/");
        break;

    case Mongo:
        implList << pair("12", replaceholder(MODEL_IMPL_GETALLJSON_MONGO, pair("model", _modelName)));
        implList << pair("objdir", "mongoobjects/");
        break;

    default:
        implList << pair("12", "");
        implList << pair("objdir", "");
        break;
    }

    implList << pair("13", mapperstr);
    return qMakePair(headerList, implList);
}


void ModelGenerator::gen(const QString &fileName, const QString &format, const QList<QPair<QString, QString>> &values)
{
    QString out = replaceholder(format, values);
    FileWriter fw(fileName);
    fw.write(out, false);
}


QString ModelGenerator::createParam(QMetaType::Type type, const QString &name)
{
    QString string;
    QString var = fieldNameToVariableName(name);

    switch (type) {
    case QMetaType::Bool:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
        string += QString::fromLatin1(QMetaType(type).name());
        string += ' ';
        string += var;
        break;

    default:
        string += QString("const %1 &%2").arg(QMetaType(type).name(), var);
        break;
    }
    return string;
}


ModelGenerator::FieldList ModelGenerator::fieldList() const
{
    return _objGen->fieldList();
}


int ModelGenerator::primaryKeyIndex() const
{
    return _objGen->primaryKeyIndex();
}


int ModelGenerator::autoValueIndex() const
{
    return _objGen->autoValueIndex();
}


int ModelGenerator::lockRevisionIndex() const
{
    return _objGen->lockRevisionIndex();
}
