#include <TfTest/TfTest>
#include "../../tviewhelper.h"
#include <TActionView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>


class ViewHelper : public TViewHelper
{
    const TActionView *actionView() const { return 0; }
};


class View : public TActionView
{
public:
    QString toString() override { return responsebody; }

    template <class T>
    QString echoed(const T &value)
    {
        responsebody.clear();
        echo(value);
        return responsebody;
    }

    template <class T>
    QString escaped(const T &value)
    {
        responsebody.clear();
        eh(value);
        return responsebody;
    }
};


class TestViewHelper : public QObject
{
    Q_OBJECT
private slots:
    void buttonToFunction();
    void inputTag_data();
    void inputTag();
    void textAreaTag_data();
    void textAreaTag();
    void submitTag();
    void submitImageTag();
    void resetTag();
    void imageTag();
    void stylesheetTag();
    void selectTag();
    void allEndTags();
    void linkToPopup();
    void jsonInScript_data();
    void jsonInScript();
    void echoString();
    void viteTagsInDevelopment();
    void viteTagsOfBuiltFiles();
    void vueComponent();
};


void TestViewHelper::buttonToFunction()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.buttonToFunction("hoge", "function", attr);
    QString result = "<input type=\"button\" value=\"hoge\" onclick=\"function; return false;\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}


void TestViewHelper::inputTag_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("value");
    QTest::addColumn<THtmlAttribute>("attr");
    QTest::addColumn<QString>("result");

    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QTest::newRow("1") << "hidden" << "hoge" << "50" << attr
                       << "<input type=\"hidden\" name=\"hoge\" value=\"50\" onclick=\"return 0;\" style=\"none\" />";
}


void TestViewHelper::inputTag()
{
    QFETCH(QString, type);
    QFETCH(QString, name);
    QFETCH(QString, value);
    QFETCH(THtmlAttribute, attr);
    QFETCH(QString, result);

    ViewHelper view;
    QString actual = view.inputTag(type, name, value, attr);
    QCOMPARE(actual, result);
}


void TestViewHelper::textAreaTag_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<int>("rows");
    QTest::addColumn<int>("columns");
    QTest::addColumn<QString>("content");
    QTest::addColumn<THtmlAttribute>("attr");
    QTest::addColumn<QString>("result");

    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QTest::newRow("1") << "hoge" << 30 << 20 << "hello" << attr
                       << "<textarea name=\"hoge\" rows=\"30\" cols=\"20\" onclick=\"return 0;\" style=\"none\">hello</textarea>";
}


void TestViewHelper::textAreaTag()
{
    QFETCH(QString, name);
    QFETCH(int, rows);
    QFETCH(int, columns);
    QFETCH(QString, content);
    QFETCH(THtmlAttribute, attr);
    QFETCH(QString, result);

    ViewHelper view;
    QString actual = view.textAreaTag(name, rows, columns, content, attr);
    QCOMPARE(actual, result);
}


void TestViewHelper::submitTag()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.submitTag("send", attr);
    QString result = "<input type=\"submit\" value=\"send\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}


void TestViewHelper::submitImageTag()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.submitImageTag("hoge.png", attr);
    QString result = "<input type=\"image\" src=\"/images/hoge.png\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}


void TestViewHelper::resetTag()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.resetTag("hoge", attr);
    QString result = "<input type=\"reset\" value=\"hoge\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}

void TestViewHelper::imageTag()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.imageTag("hoge.png", QSize(100, 200), "stop", attr);
    QString result = "<img src=\"/images/hoge.png\" width=\"100\" height=\"200\" alt=\"stop\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}

void TestViewHelper::stylesheetTag()
{
    ViewHelper view;
    THtmlAttribute attr;
    attr.append("onclick", "return 0;");
    attr.append("style", "none");
    QString actual = view.styleSheetTag("hoge.png", attr);
    QString result = "<link href=\"/css/hoge.png\" rel=\"stylesheet\" onclick=\"return 0;\" style=\"none\" />";
    QCOMPARE(actual, result);
}

void TestViewHelper::selectTag()
{
    ViewHelper view;
    QString actual1 = view.selectTag("book", 5);
    QString actual2 = view.endTag();
    QString result1 = "<select name=\"book\" size=\"5\">";
    QString result2 = "</select>";
    QCOMPARE(actual1, result1);
    QCOMPARE(actual2, result2);
}


void TestViewHelper::allEndTags()
{
    ViewHelper view;
    view.tag("div", THtmlAttribute());
    view.tag("p", THtmlAttribute());
    view.tag("b", THtmlAttribute());
    QCOMPARE(view.endTag(), QString("</b>"));
    QCOMPARE(view.allEndTags(), QString("</p></div>"));
    QCOMPARE(view.allEndTags(), QString());
}


void TestViewHelper::linkToPopup()
{
    ViewHelper view;
    QString actual = view.linkToPopup("text", QUrl("/a"), "win", QSize(300, 200), QPoint(100, 20));
    QString result = "<a href=\"/a\" onclick=\"window.open(this.href, 'win', 'width=300,height=200,top=20,left=100'); return false;\">text</a>";
    QCOMPARE(actual, result);
}


void TestViewHelper::jsonInScript_data()
{
    QTest::addColumn<QString>("text");

    QTest::newRow("script") << "</script><script>alert(1)</script>";
    QTest::newRow("comment") << "<!--<script>";
    QTest::newRow("backslash") << "\\</script>\\\\<";
    QTest::newRow("escaped") << "\\u003c &lt;";
    QTest::newRow("plain") << QString::fromUtf8("a > b & \"c\" 'd' \xe6\x97\xa5\n");
}

// JSON written in a script element must not end the element, and must keep its value
void TestViewHelper::jsonInScript()
{
    QFETCH(QString, text);

    View view;
    const QJsonObject object {{"key" + text, text}, {"list", QJsonArray {text, 1}}};
    const QJsonArray array {text, object};
    const QVariantMap map = object.toVariantMap();

    const QStringList outputs {
        view.echoed(object),
        view.echoed(array),
        view.echoed(QJsonDocument(object)),
        view.echoed(map),
    };
    for (auto &output : outputs) {
        QVERIFY2(!output.contains('<'), qPrintable(output));
    }

    QCOMPARE(QJsonDocument::fromJson(outputs[0].toUtf8()).object(), object);
    QCOMPARE(QJsonDocument::fromJson(outputs[1].toUtf8()).array(), array);
    QCOMPARE(QJsonDocument::fromJson(outputs[2].toUtf8()).object(), object);
    QCOMPARE(QJsonDocument::fromJson(outputs[3].toUtf8()).object(), object);
    QVERIFY(!view.escaped(object).contains('<'));
}

// Strings are output as they are
void TestViewHelper::echoString()
{
    View view;
    QCOMPARE(view.echoed(QString("<b>")), QString("<b>"));
    QCOMPARE(view.echoed(QVariant("<b>")), QString("<b>"));
    QCOMPARE(view.escaped(QString("<b>")), QString("&lt;b&gt;"));
}

// The files are loaded from the development server of Vite
void TestViewHelper::viteTagsInDevelopment()
{
    ViewHelper helper;
    const QString env = Tf::app()->databaseEnvironment();
    Tf::app()->setDatabaseEnvironment("dev");
    const QString actual = helper.viteTags("src/main.js");
    Tf::app()->setDatabaseEnvironment(env);
    QCOMPARE(actual, QString("<script type=\"module\" src=\"http://localhost:5173/src/main.js\"></script>"));
}

// Not only the script but the style sheets that it imports are loaded
void TestViewHelper::viteTagsOfBuiltFiles()
{
    const QString publicPath = Tf::app()->publicPath();
    QVERIFY(!QFile::exists(publicPath));
    QVERIFY(QDir().mkpath(publicPath + ".vite"));
    QFile manifest(publicPath + ".vite/manifest.json");
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(R"({"src/main.js": {"file": "assets/main-1.js", "isEntry": true, "css": ["assets/main-2.css"]}})");
    manifest.close();

    ViewHelper helper;
    const QString actual = helper.viteTags("src/main.js");
    QDir(publicPath).removeRecursively();

    QVERIFY2(actual.contains("href=\"/assets/main-2.css\""), qPrintable(actual));
    QVERIFY2(actual.contains("<script src=\"/assets/main-1.js\" type=\"module\"></script>"), qPrintable(actual));
    QVERIFY2(!actual.contains("5173"), qPrintable(actual));
}

void TestViewHelper::vueComponent()
{
    ViewHelper helper;
    const QJsonObject props {{"title", QString::fromUtf8("</script>&\"日本語")}};
    const QString html = helper.vueComponent("BlogShow", props);
    const QString head = "<div data-vue-component=\"BlogShow\"></div>\n<script id=\"BlogShow-props\" type=\"application/json\">";
    const QString tail = "</script>";

    QVERIFY2(html.startsWith(head) && html.endsWith(tail), qPrintable(html));
    const QString json = html.mid(head.length(), html.length() - head.length() - tail.length());
    QVERIFY2(!json.contains('<'), qPrintable(json));
    QCOMPARE(QJsonDocument::fromJson(json.toUtf8()).object(), props);

    // Without props
    QCOMPARE(helper.vueComponent("BlogCreate"), QString("<div data-vue-component=\"BlogCreate\"></div>\n<script id=\"BlogCreate-props\" type=\"application/json\">{}</script>"));
}

//TF_TEST_SQLLESS_MAIN(TestViewHelper)
TF_TEST_MAIN(TestViewHelper)
#include "viewhelper.moc"
