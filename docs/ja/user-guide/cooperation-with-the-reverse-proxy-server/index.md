---
title: Webサーバ・リバースプロキシとの連携
page_id: "140.0"
---

## Webサーバ・リバースプロキシとの連携

TreeFrog Framework には、個々のリクエストに応じて動的なコンテンツを送り返すアプリケーションサーバ（APサーバ）があります。すでに説明したとおり、このアプリケーションサーバはWebサーバの機能も持っており、静的なコンテンツも処理することが可能です。Web サーバ機能と言っても、単に１機能に特化しており、静的コンテンツを高速に返すだけの実装です。

中小規模の Webサイトであればこれで十分なのですが、大規模な Web システムになると Apache や nginx のWebサーバ（リバースプロキシ）と連携させて、負荷分散と安定稼働を図ることが必要になってきます。
また、SSL や圧縮レスポンスに対応したい場合も、別途Webサーバを立ち上げなければなりません。

##### 結論：  規模の大きいサイトでは Web サーバもたてろ。

<div class="center aligned" markdown="1">

**サーバサイドの役割分担**

</div>

<div class="table-div" markdown="1">

| サーバ                        | 役割                                                   |
|-------------------------------|--------------------------------------------------------|
| Webサーバ（リバースプロキシ） | 負荷分散、暗号化、圧縮、キャッシュ、静的コンテンツなど |
| APサーバ,（TreeFrog）         | 動的コンテンツ（静的コンテンツ）                       |
| DBサーバ,（RDB）              | データストア、永続化                                   |

</div><br>

Apache や nginx のリバースプロキシ設定については、ネット上に記事がたくさん見つかるので詳しくは書きませんが、基本的な考え方としてはリバースプロキシは80番ポートでリッスンし、受けたリクエストをアプリケーションサーバへ転送させるのです。当然ながら、アプリケーションサーバは、他のサービスと重複しないポート番号を割り当てる必要があります。ポート番号の設定は、application.ini ファイルの ListenPort パラメータで行います。

同一ホストでリバースプロキシとアプリケーションサーバを稼働させる場合は、それらのコネクションに UNIX ドメインソケットを使うことができます。UNIX ドメインソケットを使うメリットとして、TCPソケットよりオーバーヘッドが少ないこと、外部ホストから接続できないのでセキュリティ面でちょっと安心であることです。

アプリケーションサーバをUNIXドメインソケットに対応させる設定は、次のように ListenPort パラメータで行います。

```
 ListenPort=unix:/tmp/foo
```

※ ファイル名は適宜変更してください。

nginx でUNIXドメインソケットへのリバースプロキシをするためには、例えば次のエントリを追加します。

```
upstream backend  {
    server unix:/tmp/foo;
}
server {
    listen 80;
    server_name localhost;
    location / {
        proxy_pass        http://backend;
    }
}
```

このように設定し保存すれば完了です。あとは Web サーバと AP サーバを起動し、正常に動作するかブラウザからアクセスしてみて下さい。<br>
正常に動作しない場合は、アクセスログなどを調べてみて下さい。

## クライアントのIPアドレスを取得する

リバースプロキシの後ろでは、接続元はプロキシになります。元のクライアントの情報は、プロキシが付けるHTTPヘッダーから取得します。例えば、次のような場合に役立ちます。

- クライアントのIPアドレス： ログイン失敗の回数制限、管理画面へのアクセス制限、操作履歴の記録
- 通信方式（`https` など）： HTTP から HTTPS へのリダイレクト
- ホスト名： メールに載せる絶対URLの生成

application.ini で、ヘッダーの名前とプロキシのIPアドレスを設定してください。

```
 ForwardedHeader=X-Forwarded-For
 TrustedProxyServers=192.168.0.10, 192.168.0.11
```

`ForwardedHeader` には、`Forwarded`（RFC 7239）か `X-Forwarded-For` のどちらか一方を指定します。もう一方のヘッダーは無視されます。`TrustedProxyServers` にないアドレスから届いたリクエストでは、どちらのヘッダーも使われません。

※ 必ず、プロキシが実際に付けるヘッダーを指定してください。nginx の標準設定のように、クライアントが送った `Forwarded` ヘッダーをそのまま転送するプロキシがあります。その場合に `Forwarded` を指定すると、IPアドレスを偽装されます。

nginx で X-Forwarded-For ヘッダーを付ける例です。

```
    location / {
        proxy_set_header  X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_pass        http://backend;
    }
```

コントローラでは次のように取得します。アクセスログにも、このIPアドレスが出力されます。

```c++
QHostAddress address = httpRequest().originatingClientAddress();
QByteArray scheme = httpRequest().originatingScheme();  // "https" など
QByteArray host = httpRequest().originatingHost();
```

`originatingScheme()` は `Forwarded` ヘッダーの `proto` の値で、なければ空です。`originatingHost()` は `host` の値で、なければ Host ヘッダーの値です。`X-Forwarded-Proto` と `X-Forwarded-Host` には対応していません。そのため、通信方式を取得できるのは `ForwardedHeader=Forwarded` の場合だけです。

※ ホスト名は、クライアントが自由に指定できる値です。URLの生成などに使う前に、許可したホスト名であることを確認してください。
