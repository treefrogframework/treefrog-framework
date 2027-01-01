---
title: Web API
page_id: "050.060"
---

## Web API

Web API とは、Web 上のシステム間インターフェース、つまりデータを受け渡しするための規約のことです。この Web API を実装することで、ブラウザなどから HTTP や HTTPS を通じてデータの受け渡しができるようになります。

Web API はサービス提供側が自由に実装するわけですが、多くのクラウドサービスでは、デザイン思想は REST スタイル、データフォーマットは JSON の Web API が提供されています。

## Web API をスキャフォールディング

TreeFrog では、１つテーブルからデータを CRUD する Web API の足場を簡単に作ることができます。  
例えば、次のようなテーブルがあったとします。

```
sqlite> .schema blog
CREATE TABLE blog (id INTEGER PRIMARY KEY AUTOINCREMENT, title VARCHAR(20), body VARCHAR(200), created_at TIMESTAMP, updated_at TIMESTAMP, lock_revision INTEGER);
```

このテーブルに対して、次のコマンドで Web API の足場を作ります。

```
$ tspawn api blog
DriverType:   QSQLITE
DatabaseName: db/dbfile
HostName:
Database opened successfully
  created   models/sqlobjects/blogobject.h
  created   models/objects/blog.h
  created   models/objects/blog.cpp
  updated   models/models.pro
  created   models/apiblogservice.h
  created   models/apiblogservice.cpp
  updated   models/models.pro
  created   controllers/apiblogcontroller.h
  created   controllers/apiblogcontroller.cpp
  updated   controllers/controllers.pro
  updated   config/routes.cfg
```

コントローラやサービスクラスなどのソースファイルが生成されました。ここで作られる Web API のデータフォーマットは JSON になります。

Web API のエントリーポイントは次のようにコントローラ `apiblogcontroller.h` に定義されます。

```
class T_CONTROLLER_EXPORT ApiBlogController : public ApplicationController {
    Q_OBJECT
public slots:
    void index();                    // 一覧取得
    void search();                   // 検索（要実装）
    void get(const QString &id);     // 1件取得
    void create();                   // 新規登録
    void save(const QString &id);    // 保存（更新）
    void remove(const QString &id);  // 1件削除
};
```

これらのエントリーポイントへのルートが `config/routes.cfg` に追加されます。同じメソッドとパスのルートがすでにある場合は、追加されません。

```
get     /api/blog         ApiBlog.index
query   /api/blog         ApiBlog.search
post    /api/blog         ApiBlog.create
get     /api/blog/:param  ApiBlog.get
put     /api/blog/:param  ApiBlog.save
patch   /api/blog/:param  ApiBlog.save
delete  /api/blog/:param  ApiBlog.remove
```

次の URL も使用できます。この場合は、更新と削除にも POST メソッドを使えます。

```
/apiblog/index
/apiblog/get/(id)
/apiblog/create
/apiblog/save/(id)
/apiblog/remove/(id)
```

<span style="color: #b22222">**生成された Web API には認証がありません。**</span>サーバにアクセスできる人は誰でもデータを変更できます。公開する前に、コントローラの `preFilter()` でユーザを確認してください。また、このコントローラではセッションと CSRF 対策が無効になっています。Cookie を使わない API には、どちらも必要ないためです。ログインしたユーザのページから、セッションで認証する API として呼び出す場合は、`sessionEnabled()` と `csrfProtectionEnabled()` の2つの関数がどちらも true を返すように変更してください。詳しくは[セキュリティの章](/ja/user-guide/security/index.html){:target="_blank"}をご覧ください。

## Web API の動作確認

ソースをビルドし、サーバを起動します。

```
 $ make
 $ treefrog -e dev -d
```

curl コマンドで Web API の動作確認してみましょう。

```
$ curl -sS http://localhost:8800/api/blog
{"data":[],"limit":50,"page":1,"total":0}
```

何もデータが登録されていないので、空の一覧が取得されました。

ルートは次のコマンドで確認できます。詳しくは [URL ルーティング](/ja/user-guide/controller/url-routing.html) のページを参照してください。

```
$ treefrog --show-routes
```

## 登録、更新、削除

JSON データを POST して、データを 1 件登録します。ステータスコードは 201 で、`Location` ヘッダに登録したデータの URL が入ります。

```
$ curl -sS -i -X POST -H "Content-Type: application/json" -d '{"title":"Hello","body":"hello world"}'  http://localhost:8800/api/blog
HTTP/1.1 201 Created
Location: /api/blog/1
  :
{"data":{"body":"hello world","createdAt":"2022-05-25T16:39:02.142","id":1,"lockRevision":1,"title":"Hello","updatedAt":"2022-05-25T16:39:02.142"}}
```

ID を指定して、取得、更新、削除を行います。更新では、リクエストにないプロパティは変更されません。

```
$ curl -sS http://localhost:8800/api/blog/1
$ curl -sS -X PUT -H "Content-Type: application/json" -d '{"title":"Hi","lockRevision":1}'  http://localhost:8800/api/blog/1
$ curl -sS -X DELETE http://localhost:8800/api/blog/1
```

リクエストの `lockRevision` が現在の値と異なる場合は、他のリクエストによって更新されているので、ステータスコード 409 が返ります。省略した場合は上書きされます。

一覧はページに分けて返されます。`page` と `limit` で指定します。`limit` のデフォルトは 50、最大は 100 です。

```
$ curl -sS 'http://localhost:8800/api/blog?page=2&limit=20'
```

## 検索

QUERY メソッド（[RFC 10008](https://www.rfc-editor.org/rfc/rfc10008.html)）は、検索条件をリクエストボディで受け取る検索のためのメソッドです。サービスクラス `apiblogservice.cpp` の `search()` には最低限のコードだけが生成され、このままでは条件に関係なく先頭の 50 件を返します。検索条件の書式を決めて、`criteria` に条件を追加してください。例えば、ボディが `{"title":"Hello"}` の場合は次のようになります。

```
TCriteria criteria;
criteria.add(BlogObject::Title, request.jsonData().object().value("title").toString());
```

```
$ curl -sS -X QUERY -H "Content-Type: application/json" -d '{"title":"Hello"}'  http://localhost:8800/api/blog
```

## ステータスコード

<div class="table-div" markdown="1">

| ステータスコード | 意味 |
| ---------------- | ---- |
| 200 | 成功 |
| 201 | 登録した |
| 204 | 削除した。ボディはない |
| 400 | ボディが JSON のオブジェクトでない、または Content-Type が application/json でない |
| 404 | データが存在しない |
| 405 | その URL では使用できないメソッド |
| 409 | 他のリクエストによって更新された、または主キーがすでに存在する |
| 422 | 値が不正 |
| 500 | データベースのエラー |

</div><br>

エラーは [RFC 9457](https://www.rfc-editor.org/rfc/rfc9457.html){:target="_blank"}（Problem Details）の形式で返され、Content-Type は `application/problem+json` です。`detail` はエラーの説明です。`errors` はプロパティごとのメッセージで、ある場合だけ含まれます。`pointer` はリクエストボディ内の位置を表します。

```
{"detail":"Invalid values","errors":[{"detail":"Required","pointer":"#/title"}],"status":422,"title":"Unprocessable Content","type":"about:blank"}
```

自分で書いたコントローラからこの形式のエラーを返すには、`renderProblemDetails()` を呼び出します。`status` の値は、レスポンスのステータスコードにも設定されます。

```c++
renderProblemDetails({
    {"type", "about:blank"},
    {"title", "Conflict"},
    {"status", (int)Tf::StatusCode::Conflict},
    {"detail", "Updated by another request"},
});
```

存在しない URL への 404 や例外による 500 など、アクションの代わりにフレームワークが返すエラーも、`detail` と `errors` がないことを除いて同じ形式です。ただし、JSON になるのはクライアントが `Accept: application/json` を送った場合だけで、それ以外は HTML です。[エラー表示](/ja/user-guide/view/static-contents.html){:target="_blank"}を参照してください。

## 値を検証する

クライアントが設定できるプロパティは、サービスクラス `apiblogservice.cpp` の `writableProperties` に列挙されています。値は検証されないので、`create()` と `save()` にコードを追加してください。

```
if (values.value("title").toString().isEmpty()) {
    return error(Tf::StatusCode::UnprocessableContent, "Invalid values", {{"title", "Required"}});
}
```

## 返却するプロパティを制限する

スキャフォールディング後のソースでは、DB レコードのカラムの全データが返却されていましたが、返却データ（プロパティ）を制限してみましょう。

サービスクラス `apiblogservice.cpp` を編集します。

```
ApiBlogService::Response ApiBlogService::index(const THttpRequest &request)
{
     :
    QJsonObject json {
        {"data", tfConvertToJsonArray(list, {"id", "title", "body"})},  // ←ここ
     :
}

ApiBlogService::Response ApiBlogService::get(int id)
{
     :
    return {Tf::StatusCode::OK, {{"data", model.toJsonObject({"id", "title", "body"})}}};  // ←ここ
}
```

ビルド後に、curl コマンドで確認してみると、指定したプロパティのみ返却されています。

```
$ curl -sS http://localhost:8800/api/blog
{"data":[{"body":"hello world","id":1,"title":"Hello"}],"limit":50,"page":1,"total":1}

$ curl -sS http://localhost:8800/api/blog/1
{"data":{"body":"hello world","id":1,"title":"Hello"}}
```

## Bearer トークンによる認証

Bearer トークン（[RFC 6750](https://www.rfc-editor.org/rfc/rfc6750.html){:target="_blank"}）は、リクエストごとに `Authorization` ヘッダで送信されるトークンです。フレームワークは次の2つの関数を提供します。トークンの形式、保存方法、検証はアプリケーションで決めます。

- リクエストの `bearerToken()` は、`Authorization: Bearer` ヘッダのトークンを返します。正しいトークンがない場合は空を返します。
- コントローラの `renderUnauthorized()` は、ステータスコード 401 を `WWW-Authenticate` ヘッダを付けて返します。

ここでは、ランダムな文字列をトークンとして発行する例を示します。[認証](/ja/user-guide/helper-reference/authentication.html){:target="_blank"}の章のユーザモデルクラス `User` を使用します。

まず、トークンのテーブル、モデル、コントローラを作成します。`expires_at` は 1970 年からの秒数です。PostgreSQL と MySQL では、INTEGER の代わりに BIGINT を使ってください。

```sql
 > CREATE TABLE api_token ( token_hash VARCHAR(64) PRIMARY KEY, username VARCHAR(128) NOT NULL, expires_at INTEGER NOT NULL );
```

```
 $ tspawn model api_token
 $ tspawn controller apilogin create
```

`ApiToken` クラスに2つの関数を追加します。データベースが漏洩してもトークンを使われないように、ハッシュだけを保存します。

models/objects/apitoken.h

```c++
    static QByteArray issue(const QString &username);
    static ApiToken authenticate(const QByteArray &token);
```

models/objects/apitoken.cpp

```c++
#include <QCryptographicHash>
#include <QRandomGenerator>

static QString hashToken(const QByteArray &token)
{
    return QCryptographicHash::hash(token, QCryptographicHash::Sha256).toHex();
}

// 新しいトークンを返す。後からデータベースで調べることはできない
QByteArray ApiToken::issue(const QString &username)
{
    quint32 random[8];  // 256 ビット
    QRandomGenerator::system()->fillRange(random);
    const QByteArray token = QByteArray((const char *)random, sizeof(random)).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const auto expiresAt = QDateTime::currentSecsSinceEpoch() + 30 * 24 * 3600;  // 30 日間

    const auto model = ApiToken::create(hashToken(token), username, expiresAt);
    return model.isNull() ? QByteArray() : token;
}

// トークンが存在しないか期限切れの場合は、null オブジェクトを返す
ApiToken ApiToken::authenticate(const QByteArray &token)
{
    if (token.isEmpty()) {
        return ApiToken();
    }
    const auto model = ApiToken::get(hashToken(token));
    return (model.expiresAt() > QDateTime::currentSecsSinceEpoch()) ? model : ApiToken();
}
```

認証したユーザにトークンを返すアクションを実装します。`objects/apitoken.h` と `objects/user.h` をインクルードし、生成された `ApiBlogController` と同じように、ヘッダで `sessionEnabled()` と `csrfProtectionEnabled()` が false を返すようにオーバーライドします。

```c++
void ApiloginController::create()
{
    const QJsonObject json = request().jsonData().object();
    const auto user = User::authenticate(json["username"].toString(), json["password"].toString());
    if (user.isNull()) {
        renderUnauthorized();
        return;
    }
    const QByteArray token = ApiToken::issue(user.username());
    renderJson(QJsonObject {{"token", QString::fromLatin1(token)}});
}
```

*config/routes.cfg* にルートを追加します。

```
post /api/login  Apilogin.create
```

API の `preFilter()` でトークンを確認します。ヘッダに `bool preFilter() override;` を宣言してください。

```c++
bool ApiBlogController::preFilter()
{
    const auto token = ApiToken::authenticate(request().bearerToken());
    if (token.isNull()) {
        renderUnauthorized();
        return false;
    }
    return true;
}
```

`token.username()` でユーザ名がわかります。ユーザに権限がない場合は、401 ではなく、`renderErrorResponse(Tf::StatusCode::Forbidden)` でステータスコード 403 を返します。ログアウトするには、`token.remove()` でトークンを削除します。

```
$ curl -sS -X POST -H "Content-Type: application/json" -d '{"username":"alice","password":"secret"}'  http://localhost:8800/api/login
{"token":"XsXLxBDcBgHeDaf8x6mStZIotWMZE8K1z3eGGysw8kU"}

$ curl -sS -H "Authorization: Bearer XsXLxBDcBgHeDaf8x6mStZIotWMZE8K1z3eGGysw8kU"  http://localhost:8800/api/blog
{"data":[],"limit":50,"page":1,"total":0}

$ curl -sS -i -H "Accept: application/json"  http://localhost:8800/api/blog
HTTP/1.1 401 Unauthorized
WWW-Authenticate: Bearer realm="api"
  :
{"status":401,"title":"Unauthorized","type":"about:blank"}
```

- トークンは、持っている人なら誰でも使えます。HTTPS を使用し、トークンをログや URL に書かないでください。
- 外部のサービスが発行した JWT を使用する場合は、`bearerToken()` の値を JWT のライブラリに渡してください。フレームワークは JWT を検証しません。

## 別のオリジンのページから呼び出す（CORS）

ブラウザは初期状態では、別のオリジンのページが API のレスポンスを読むことを許可しません。オリジンとはスキーム、ホスト、ポートの組み合わせのことで、`http://localhost:5173` と `http://localhost:8800` は別のオリジンです。許可するには、オリジンを *config/application.ini* に指定して、サーバを再起動します。

```
Cors.AllowedOrigins="https://www.example.com, http://localhost:5173"
```

<div class="table-div" markdown="1">

| 設定 | デフォルト | 意味 |
| ---- | ---------- | ---- |
| Cors.AllowedOrigins | （空） | レスポンスを読むことを許可するオリジン。`*` はすべて。空の場合、CORS は無効 |
| Cors.AllowedHeaders | Content-Type, Authorization | ページが送信できるリクエストヘッダ |
| Cors.ExposedHeaders | （空） | 基本的なものに加えて、スクリプトが読めるレスポンスヘッダ。`Location` など |
| Cors.AllowCredentials | false | クッキーを伴うリクエストを許可する。`*` とは併用できない |
| Cors.MaxAge | 600 | ブラウザがプリフライトリクエストの結果をキャッシュできる秒数 |

</div><br>

この設定は、エラーのレスポンスや静的ファイルも含めて、アプリケーション全体に適用されます。オリジンは全体が一致するかどうかで比較されます。パスや末尾の `/` を付けずに記述してください。`https://*.example.com` のようなワイルドカードは使用できません。ブラウザが事前に送信する OPTIONS リクエスト（プリフライトリクエスト）にはフレームワークが応答し、`preFilter()` やアクションは呼び出されません。

- <span style="color: #b22222">**CORS はアクセス制御ではありません。**</span>別のオリジンからのリクエストもサーバに届き、処理されることがあります。制限されるのはレスポンスを読むことだけです。認証と CSRF 対策は別に必要です。
- セッションのクッキーは、`app.example.com` から `api.example.com` のように同じサイト内であれば送信されますが、別のサイトからは送信されません。

## まとめ

スキャフォールディングでシンプルな Web API を作成することができました。

実際のケースでは、このスキャフォールディングで作られた実装では不十分でしょう。例えば、2 つ以上のテーブルからデータを取得し、階層化された JSON データを返すことがあります。その場合はサービスクラスなどを適宜修正して、実装してください。
