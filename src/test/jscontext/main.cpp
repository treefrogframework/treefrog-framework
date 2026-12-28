#include <TfTest/TfTest>
#include <QJSEngine>
#include <QJSValue>
#include <QLoggingCategory>
#include "../../tjsmodule.h"
#include "../../tjsinstance.h"
#include "../../tjsloader.h"
#include "../../treactcomponent.h"
#ifdef __GLIBC__
#if __GLIBC_PREREQ(2, 33)
#include <malloc.h>
#define HAVE_MALLINFO2
#endif
#endif


class JSContext : public QObject
{
    Q_OBJECT
    QString jsxTransform(const QString &jsx);
    QString jsxTransformFile(const QString &file);

private slots:
    void initTestCase();
    void compileJsxWithoutTransformer();
    void eval_data();
    void eval();
    void callAsConstructor_data();
    void callAsConstructor();
    void require_data();
    void require();
    void requireExports_data();
    void requireExports();
    void callFunc_data();
    void callFunc();
    void callFunc1_data();
    void callFunc1();
    void callFuncArgs();
    void transform_data();
    void transform();
    void load_data();
    void load();
    void react_data();
    void react();
    void reactjsx_data();
    void reactjsx();
    void reactjsxCommonJs_data();
    void reactjsxCommonJs();
    void reactComponent_data();
    void reactComponent();
    void reactComponentLeak();
    void benchmark();
};


void JSContext::initTestCase()
{
    // Suppresses the large number of warnings on the bundled scripts, such as react.js
    QLoggingCategory::setFilterRules("qt.qml.usedbeforedeclared=false");
    TJSLoader::setDefaultSearchPaths({"."});
}


void JSContext::compileJsxWithoutTransformer()
{
    // Must be tested first, because the loaded JSXTransformer is cached
    const QString currentDir = QDir::currentPath();
    auto restore = qScopeGuard([&]() {
        QDir::setCurrent(currentDir);
        TJSLoader::setDefaultSearchPaths({"."});
    });
    QVERIFY(QDir::setCurrent("js"));
    TJSLoader::setDefaultSearchPaths({});

    QCOMPARE(TJSLoader::compileJsx("<div/>"), QString());

    const QString jsx = QDir::current().absoluteFilePath("react_samlple.jsx");
    TReactComponent component(jsx, {QDir::currentPath()});
    QCOMPARE(component.renderToString("<MyComponent/>"), QString());
}


void JSContext::eval_data()
{
    QTest::addColumn<QString>("expr");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "1 + 2" << "3";
    QTest::newRow("02") << "'hello' + ' world!'" << "hello world!";
    QTest::newRow("03") << "(function(a){return a*a;})(5)" << "25";
    QTest::newRow("04") << "(function(s){return s+s;})('orange')" << "orangeorange";
    QTest::newRow("05") << "(s => s + s)('orange')" << "orangeorange";
    QTest::newRow("06") << "(s => s * s)(4)" << "16";
}


void JSContext::eval()
{
    QFETCH(QString, expr);
    QFETCH(QString, output);

    TJSModule js;
    auto result = js.evaluate(expr).toString();
    QCOMPARE(result, output);
}


void JSContext::callAsConstructor_data()
{
    QTest::addColumn<QString>("module");
    QTest::addColumn<QString>("className");
    QTest::addColumn<QString>("arg");
    QTest::addColumn<QString>("method");
    QTest::addColumn<QString>("methodArg");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "./js/hello" << "Hello" << "Taro" << "hello" << QString()
                        << "My name is Taro";
    QTest::newRow("02") << "./js/hello" << "Hello" << QString() << "hello" << QString()
                        << "My name is ";
}


void JSContext::callAsConstructor()
{
    QFETCH(QString, module);
    QFETCH(QString, className);
    QFETCH(QString, arg);
    QFETCH(QString, method);
    QFETCH(QString, methodArg);
    QFETCH(QString, output);

    TJSModule *js = TJSLoader(module).load();
    QVERIFY(js);
    if (js) {
        auto instance = js->callAsConstructor(className, arg);
        QCOMPARE(instance.isError(), false);
        auto result1 = instance.call(method, methodArg).toString();
        QCOMPARE(result1, output);
    }
}


void JSContext::require_data()
{
    QTest::addColumn<QString>("module");
    QTest::addColumn<QString>("className");
    QTest::addColumn<QString>("arg");
    QTest::addColumn<QString>("method");
    QTest::addColumn<QString>("methodArg");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "./js/mobile-detect" << "MobileDetect" << "Mozilla/5.0 (Linux; U; Android 4.0.3; en-in; SonyEricssonMT11i Build/4.1.A.0.562) AppleWebKit/534.30 (KHTML, like Gecko) Version/4.0 Mobile Safari/534.30"
                        << "version" << "Android"
                        << "4.03";
}


void JSContext::require()
{
    QFETCH(QString, module);
    QFETCH(QString, className);
    QFETCH(QString, arg);
    QFETCH(QString, method);
    QFETCH(QString, methodArg);
    QFETCH(QString, output);

    { // Test 1
        TJSLoader loader(className, module);
        TJSModule *js = loader.load();
        QVERIFY(js);
        if (js) {
            auto instance = js->callAsConstructor(className, arg);
            QCOMPARE(instance.isError(), false);
            auto result1 = instance.call(method, methodArg).toString();
            QCOMPARE(result1, output);
        }
    }
    { // Test 2
        auto instance = TJSLoader(module).loadAsConstructor(arg);
        QCOMPARE(instance.isError(), false);
        auto result2 = instance.call(method, methodArg).toString();
        QCOMPARE(result2, output);
    }
}


void JSContext::requireExports_data()
{
    QTest::addColumn<QStringList>("modules");  // assigned to the variables m0, m1, ...
    QTest::addColumn<QString>("expr");
    QTest::addColumn<QString>("output");

    QTest::newRow("exports") << QStringList {"exports"} << "m0.hello('world')" << "Hello world";
    QTest::newRow("no exports") << QStringList {"sub", "noexports"} << "JSON.stringify(m1)" << "{}";
    QTest::newRow("members 1") << QStringList {"member1", "member2"} << "JSON.stringify(m0)" << "{\"one\":1}";
    QTest::newRow("members 2") << QStringList {"member1", "member2"} << "JSON.stringify(m1)" << "{\"two\":2}";
    QTest::newRow("same module") << QStringList {"member1", "member1"} << "m0 === m1" << "true";
    QTest::newRow("cycle") << QStringList {"cycle1"} << "m0.other()" << "cycle2,cycle1";
    QTest::newRow("cycle, both") << QStringList {"cycle1", "cycle2"} << "m1.other()" << "cycle1";
    QTest::newRow("empty") << QStringList {"empty"} << "JSON.stringify(m0)" << "{}";
    QTest::newRow("comment at end") << QStringList {"comment"} << "m0" << "comment";
}


void JSContext::requireExports()
{
    QFETCH(QStringList, modules);
    QFETCH(QString, expr);
    QFETCH(QString, output);

    TJSModule js;
    for (int i = 0; i < modules.count(); i++) {
        js.import("m" + QString::number(i), "./js/" + modules[i] + ".js");
    }
    QCOMPARE(js.evaluate(expr).toString(), output);
}


void JSContext::callFunc_data()
{
    QTest::addColumn<QString>("func");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "function(){return 1+2;}" << "3";
    QTest::newRow("02") << "function(){return 'hello'+' world!';}" << "hello world!";
    QTest::newRow("03") << "function(){return \"hello\"+\" world.\";}" << "hello world.";
}


void JSContext::callFunc()
{
    QFETCH(QString, func);
    QFETCH(QString, output);

    TJSModule js;
    auto result = js.call(func).toString();
    QCOMPARE(result, output);
}


void JSContext::callFunc1_data()
{
    QTest::addColumn<QString>("func");
    QTest::addColumn<QString>("arg");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "function(a){return a*a;}" << "4" << "16";
    QTest::newRow("02") << "function(s){return 'Hello '+s;}" << "world" << "Hello world";
}


void JSContext::callFunc1()
{
    QFETCH(QString, func);
    QFETCH(QString, arg);
    QFETCH(QString, output);

    TJSModule js;
    auto result = js.call(func, arg).toString();
    QCOMPARE(result, output);
}


void JSContext::callFuncArgs()
{
    const QString join = "function(){return Array.prototype.slice.call(arguments).join('-');}";

    TJSModule js;
    QCOMPARE(js.call(join).toString(), QString(""));
    QCOMPARE(js.call(join, QJSValueList {"a"}).toString(), QString("a"));
    QCOMPARE(js.call(join, QJSValueList {"a", "b"}).toString(), QString("a-b"));
    QCOMPARE(js.call(join, QJSValueList {"a", "b", "c"}).toString(), QString("a-b-c"));
    QCOMPARE(js.call(join, QJSValueList {"x", "y", "z"}).toString(), QString("x-y-z"));
    QCOMPARE(js.call("function(a, b){return a - b;}", QJSValueList {10, 3}).toInt(), 7);

    // More than 10 arguments
    QJSValueList args;
    QStringList expected;
    for (int i = 0; i < 12; i++) {
        args << i;
        expected << QString::number(i);
    }
    QCOMPARE(js.call(join, args).toString(), expected.join('-'));
}


void JSContext::transform_data()
{
    QTest::addColumn<QString>("jsx");
    QTest::addColumn<QString>("output");

    QTest::newRow("01") << "<HelloWorld />" << "React.createElement(HelloWorld, null)";
    QTest::newRow("02") << "<HelloWorld/>" << "React.createElement(HelloWorld, null)";
    QTest::newRow("03") << "<hello/>" << "React.createElement(\"hello\", null)";
}


void JSContext::transform()
{
    QFETCH(QString, jsx);
    QFETCH(QString, output);

    TJSModule *js = TJSLoader("JSXTransformer", "JSXTransformer").load();
    QVERIFY(js);
    if (js) {
        auto result = js->call("JSXTransformer.transform", QJSValue(jsx)).property("code").toString();
        QCOMPARE(result, output);
    }
}


void JSContext::reactComponentLeak()
{
#ifdef HAVE_MALLINFO2
    auto create = [](int count) {
        for (int i = 0; i < count; i++) {
            TReactComponent component("Hello");
        }
        return mallinfo2().uordblks;
    };
    const size_t before = create(100);
    const size_t after = create(2000);
    QVERIFY2(after < before + 2000 * 16, qPrintable(QString("leaked %1 bytes").arg(after - before)));
#else
    QSKIP("mallinfo2() is required");
#endif
}


void JSContext::benchmark()
{
    TJSModule *js = TJSLoader("JSXTransformer", "JSXTransformer").load();
    QVERIFY(js);
    if (js) {
        QBENCHMARK {
            auto res = js->call("JSXTransformer.transform", QString("<HelloWorld />"));
            //qDebug() << res.property("code").toString();
        }
    }
}


void JSContext::load_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("variable");
    QTest::addColumn<QString>("result");

    QTest::newRow("01") << "./js/main.js" << "sub('world')" << "Hello world";
    QTest::newRow("02") << "./js/main.js" << "sub2('world')" << "Hello world";
    QTest::newRow("03") << "./js/main.js" << "sub2('世界', 'ja')" << QString::fromUtf8("こんにちは 世界");
}


void JSContext::load()
{
    QFETCH(QString, file);
    QFETCH(QString, variable);
    QFETCH(QString, result);

    TJSModule *js = TJSLoader(file).load();
    QVERIFY(js);
    if (js) {
        QString output = js->evaluate(variable).toString();
        //qDebug() << qUtf8Printable(output);
        QCOMPARE(output, result);
    }
}


void JSContext::react_data()
{
    QTest::addColumn<QString>("variable");
    QTest::addColumn<QString>("result");

    QTest::newRow("01") << "JSXTransformer.transform('<HelloWorld />')['code']"
                        << "React.createElement(HelloWorld, null)";
    QTest::newRow("02") << "ReactDOMServer.renderToString(React.createElement('div'))"
                        << "<div data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"1998851930\"></div>";
}


void JSContext::react()
{
    QFETCH(QString, variable);
    QFETCH(QString, result);

    TJSModule js;
    js.import("JSXTransformer", "JSXTransformer.js");
    js.import("React", "react.js");
    js.import("ReactDOMServer", "react-dom-server.js");

    QString output = js.evaluate(variable).toString();
    QCOMPARE(output, result);
}

void JSContext::reactjsx_data()
{
    QTest::addColumn<QString>("jsxfile");
    QTest::addColumn<QString>("func");
    QTest::addColumn<QString>("result");

    QTest::newRow("01") << QString()
                        << "ReactDOMServer.renderToString(<div/>)"
                        << "<div data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"1998851930\"></div>";
    QTest::newRow("02") << "./js/react_samlple.jsx"
                        << "ReactDOMServer.renderToString(React.createElement(MyComponent, null))"
                        << "<div data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"999625590\">Hello World</div>";
    QTest::newRow("03") << "./js/react_samlple.jsx"
                        << "ReactDOMServer.renderToString(<MyComponent/>)"
                        << "<div data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"999625590\">Hello World</div>";
    QTest::newRow("04") << QString()
                        << "ReactDOMServer.renderToString(<ReactBootstrap.Button/>)"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-1170727044\"></button>";
    QTest::newRow("05") << QString("js/react_bootstrap_sample.jsx")
                        << "ReactDOMServer.renderToString(<Button/>)"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-1170727044\"></button>";
    QTest::newRow("06") << QString("js/react_bootstrap_sample.jsx")
                        << "ReactDOMServer.renderToString(SimpleButton)"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-2128928290\">Sample</button>";
    QTest::newRow("07") << QString("js/react_bootstrap_sample.jsx")
                        << "ReactDOMServer.renderToString(HelloButton)"
                        << "<button type=\"button\" class=\"btn btn-lg btn-primary\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"1455956979\">Hello</button>";
}


void JSContext::reactjsx()
{
    QFETCH(QString, jsxfile);
    QFETCH(QString, func);
    QFETCH(QString, result);

    auto *js = TJSLoader("reactmodule").load();
    QVERIFY(js);
    if (js) {
        // Loads JSX
        if (!jsxfile.isEmpty()) {
            js->evaluate(jsxTransformFile(jsxfile), jsxfile);
        }
        QString fn = jsxTransform(func);
        QString output = js->evaluate(fn).toString();
        QCOMPARE(output, result);
    }
}


void JSContext::reactjsxCommonJs_data()
{
    QTest::addColumn<QString>("jsfile");
    QTest::addColumn<QString>("result");

    QTest::newRow("01") << "./js/react_bootstrap_require.js"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-1170727044\"></button>";
    QTest::newRow("02") << "./js/react_bootstrap_require2.js"
                        << "<div class=\"commentBox\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"1812930776\">Hello, world! I am a CommentBox.</div>";
}


void JSContext::reactjsxCommonJs()
{
    QFETCH(QString, jsfile);
    QFETCH(QString, result);

    TJSModule js;

    // Loads JSX
    QString output = js.import(jsfile).toString();
    QCOMPARE(output, result);
}


void JSContext::reactComponent_data()
{
    QTest::addColumn<QString>("jsxfile");
    QTest::addColumn<QString>("component");
    QTest::addColumn<QString>("result");

    QTest::newRow("01") << "js/react_samlple.jsx" << "<MyComponent/>"
                        << "<div data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"999625590\">Hello World</div>";
    QTest::newRow("02") << "js/react_bootstrap_sample.jsx" << "<Button/>"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-1170727044\"></button>";
    QTest::newRow("03") << "js/react_bootstrap_sample.jsx" << "SimpleButton"
                        << "<button type=\"button\" class=\"btn btn-default\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"-2128928290\">Sample</button>";
    QTest::newRow("04") << "js/react_bootstrap_sample.jsx" << "HelloButton"
                        << "<button type=\"button\" class=\"btn btn-lg btn-primary\" data-reactroot=\"\" data-reactid=\"1\" data-react-checksum=\"1455956979\">Hello</button>";
}


void JSContext::reactComponent()
{
    QFETCH(QString, jsxfile);
    QFETCH(QString, component);
    QFETCH(QString, result);

    TReactComponent comp(jsxfile);
    comp.import("ReactBootstrap", "react-bootstrap");

    // Loads JSX
    QString output = comp.renderToString(component);
    QCOMPARE(output, result);
}


QString JSContext::jsxTransform(const QString &jsx)
{
    auto module = TJSLoader("Jtf", "JSXTransformer").load();
    auto val = module->call("Jtf.transform", jsx);
    return val.property("code").toString();
}

QString JSContext::jsxTransformFile(const QString &file)
{
    QFile script(file);
    if (!script.open(QIODevice::ReadOnly)) {
        // open error
        printf("open error: %s\n", qUtf8Printable(file));
        return QString();
    }

    QTextStream stream(&script);
    QString contents = stream.readAll();
    script.close();
    return jsxTransform(contents);
}

TF_TEST_MAIN(JSContext)
#include "main.moc"
