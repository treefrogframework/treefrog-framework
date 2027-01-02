---
title: Vite + Vue
page_id: "070.015"
---

## Vite + Vue

Vite はフロントエンド開発のための高速ビルドツールであり、Vue.js の作者によって開発されました。ただし、Vite 自体はビルドツールであるので、Vue.js や React などのフロントエンドフレームワークと組み合わせて使用することになります。

フロントエンドフレームワークを使用する場合、Webアプリケーションの構成は、一般に SPA（Single Page Application）や MPA（Multi Page Application）スタイルで設計されます。

TreeFrog では、MPA スタイルの Vite+Vue 向けスキャフォールド（開発用の足場）を作成することが可能となっています。この時のフロントエンドとバックエンドの役割分担は次の通りです。

<div class="table-div" markdown="1">

| サイド           |   役割          |
| --------------- | --------------- |
| フロントエンド   | UI、ページレイアウト (HTML/CSS)、アニメーション |
| バックエンド     | リクエスト受取、ページ遷移、DBアクセス、ビジネスロジック |

</div><br>

ページごとに独立した構成となる MPA スタイルは比較的シンプルであるので、中小規模のサイトに適していると言えるでしょう。


## Vite + Vue 向けのアプリケーションスケルトンを生成

まず[チュートリアル](/ja/user-guide/tutorial/index.html){:target="_blank"}のページを読み、大まかな流れを理解しておいてください。次では、チュートリアルと同様に blogapp という名で Vite+Vue 向けのスケルトンを作ります。Node.js と Yarn が必要なので、予めインストールしておいてください。Yarn がない場合、次の`tspawn new`コマンドは何も作成せずに終了します。

まず、アプリケーション生成時に`--template`オプションを指定します。フロントエンドのソースコードは、`tspawn` が`yarn create vite`コマンドを実行して _frontend_ ディレクトリに作成します。続けて`yarn`コマンドを実行し、必要なモジュールをインストールします。ネットワーク接続が必要です。

```
 $ tspawn new blogapp --template vite+vue
  created   blogapp
  created   blogapp/controllers
  created   blogapp/models
  created   blogapp/models/sqlobjects
   :
  created   blogapp/frontend
  created   blogapp/frontend/src/main.js
  created   blogapp/frontend/vite.config.js
  created   blogapp/frontend/node_modules
```

モジュールのインストールに失敗すると警告が表示されます。その場合や、Git などから取得したソースコードで _frontend/node_modules_ がない場合は、_frontend_ ディレクトリで`yarn`を一度実行してください。

_src/main.js_ と _vite.config.js_ は TreeFrog 用のファイルです。_frontend_ ディレクトリのその他のファイルには _App.vue_ や _HelloWorld.vue_ など不要なコードがあるので、適宜変更または削除して構いません。

次にスキャフォールドを作ります。その前に、チュートリアルを参考にしてデータベースの設定（config/database.ini）やテーブルの作成は済ませておいてください。

```
 $ cd blogapp
 $ tspawn scaffold blog
  DriverType:   QSQLITE
  DatabaseName: db/blogdb
  HostName:
  Database opened successfully
  created   models/sqlobjects/blogobject.h
  created   models/objects/blog.h
  created   models/objects/blog.cpp
  updated   models/models.pro
  created   controllers/blogcontroller.h
  created   controllers/blogcontroller.cpp
  updated   controllers/controllers.pro
  created   models/blogservice.h
  created   models/blogservice.cpp
  updated   models/models.pro
  created   views/blog
  created   views/blog/index.erb
  created   views/blog/show.erb
  created   views/blog/create.erb
  created   views/blog/save.erb
  created   frontend/src/types/Blog.ts
  created   frontend/src/components/BlogIndex.vue
  created   frontend/src/components/BlogShow.vue
  created   frontend/src/components/BlogCreate.vue
  created   frontend/src/components/BlogSave.vue
   :
 Vite: (in the directory 'frontend')
  Run `yarn dev` and keep it running while using `treefrog -e dev -r`.
  Run `yarn build` for the release version, before starting the server.
```

最後に表示されるように、画面を表示するには Vite のコマンドが必要です。どちらも _frontend_ ディレクトリで実行します。詳しくは後述します。

<div class="table-div" markdown="1">

| 起動方法 | 必要なコマンド |
| -------- | -------------- |
| 開発モード（`treefrog -e dev -r`） | `yarn dev` を実行し、開発中は動かしたままにする |
| リリース版 | サーバを起動する前に `yarn build` を実行する |

</div><br>

ERBファイルとともに、Vueファイルも作成されました。_Blog.ts_ は、Vueファイルに渡すデータの TypeScript の型を、テーブルの列から定義したものです。ビルドするために TypeScript をインストールする必要はありません。

```
// The JSON object of the model Blog
export type Blog = {
  id: number
  title: string
  body: string
  createdAt: string
  updatedAt: string
  lockRevision: number
}
```

テーブルの列を追加、削除または変更したときは、`tspawn scaffold` を再度実行してください。_frontend_ ディレクトリでは _Blog.ts_ だけが更新されます（確認なしで上書きされるので、このファイルは編集しないでください）。既存のVueファイルは変更されず `skipped` と表示されるので、_Blog.ts_ に合わせて自分で修正してください。Vueファイルを作り直したい場合は、そのファイルを削除してから実行します。`tspawn model` でも、_Blog.ts_ がすでにあれば更新されます。

```
  updated   frontend/src/types/Blog.ts
  skipped   frontend/src/components/BlogIndex.vue
  skipped   frontend/src/components/BlogShow.vue
  skipped   frontend/src/components/BlogCreate.vue
  skipped   frontend/src/components/BlogSave.vue
```

index.erb を見てみましょう。
```
<% tfetch(QJsonObject, props); %>
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>Blog: index</title>
  <%== viteTags("src/main.js") %>
  <meta name="authenticity_token" content="<%= authenticityToken() %>">
</head>
<body>
<%== vueComponent("BlogIndex", props) %>
</body>
</html>
```

この例では、エントリーポイントは main.js です。`viteTags()` は、それを読み込むタグを出力します。`-e dev` で起動したときは Vite 開発サーバ（_config/development.ini_ の `Vite.DevServerUrl`）から読み込み、それ以外のときは Vite がビルドした JavaScript と CSS のファイルを読み込みます。

`vueComponent()` は次の2つの要素を出力します。フロントエンドアプリケーションは `<div>` の部分に差し込まれ、データは `<script>` の中に JSON 形式で書き込まれます。データに含まれる `<` は `\u003C` として出力されるので、`</script>` のような文字列があってもタグは途中で終わりません。

```
<div data-vue-component="BlogIndex"></div>
<script id="BlogIndex-props" type="application/json">{"items":[ ... ]}</script>
```


生成された _src/main.js_ は、次のように JSON データを渡してフロントエンドアプリケーションを起動します。以前のバージョンで作ったアプリケーションでは、手動で編集してください。
```
import { createApp, defineAsyncComponent } from 'vue'

// Import components
const modules = import.meta.glob('./components/*.vue')

// Mount the components that vueComponent() of TreeFrog outputs in the page
document.addEventListener('DOMContentLoaded', () => {
  document.querySelectorAll('[data-vue-component]').forEach(element => {
    const name = element.dataset.vueComponent
    const mod = modules[`./components/${name}.vue`]
    if (mod) {
      const rawProps = document.getElementById(name + '-props')?.textContent?.trim()
      const props = JSON.parse(rawProps || '{}')
      createApp(defineAsyncComponent(mod), props).mount(element)
    } else {
      console.error(`Component not found: ${name}.vue`)
    }
  })
})
```

このように、バックエンドからフロントエンドへ渡すデータは、HTML 上に JSON 形式で直接埋め込み、createApp 関数でフロントエンドアプリケーションを起動する際に引数として渡します。逆に、フロントエンドからバックエンドにデータを渡し方は一般的なHTMLのケースと同じであり、フォームデータを POST することで行います。MPA 構成では、多くのページにおいて Web API を使わずにデータの受け渡しが可能です。

## 開発モードで起動

チュートリアルにある手順で C++ コードをビルドしてください。ビルド完了後、開発モードでバックエンドサーバを起動します。

次の例の`-r`は自動読み込みオプションであり、C++を修正してビルドが完了すると、バックエンドアプリケーションが自動で読み込まれます。バックエンドサーバを再起動する必要がありません。Windows では`-r`を使えないので、付けずに起動してください。また、`-e dev`オプションを指定することによって database.ini の dev エントリーの設定が使用されています。
```
 $ treefrog -e dev -r
  (止める場合は Ctrl + c )
```

別のターミナルで、Vite開発サーバを起動します。画面は Vite から読み込む JavaScript が表示するので、**開発モードでは必ず起動し、`treefrog -e dev -r` を使う間は動かしたままにしてください**。起動していないと、ページは真っ白になります。

Vite開発サーバを使うと、フロントエンドの修正を自動で即座に反映させることができます（HMR：Hot Module Replacement）。ブラウザで再読み込みする必要もなく、とても便利です。但し、Vite 開発サーバは開発時のみに使用するものであり、正式リリース版では必要ありません。
```
 $ cd frontend
 $ yarn dev
```

`treefrog` は、Vite開発サーバに接続できたことを端末と _log/treefrog.log_ に出力します。起動から約5秒たっても接続できないときは、警告を出力します。`-d`オプションで起動した場合は、ログファイルだけに出力します。

```
 TreeFrog application servers started up. port:8800 MPM:thread environment:dev
 Vite development server is not running: http://localhost:5173  Run `yarn dev` in the directory 'frontend'.
 Connected to the Vite development server: http://localhost:5173
```

接続先の URL は、_config/development.ini_ の `Vite.DevServerUrl` で指定できます。`viteTags()` が出力する URL にも使われます。指定がない場合は `http://localhost:5173` です。

```
Vite.DevServerUrl=http://localhost:5173
```

[http://localhost:8800/blog](http://localhost:8800/blog){:target="_blank"} にアクセスすると、ひととおりの CRUD は動作していると思います。Vite の機能によって、フロントエンドを修正し保存するとその内容が即座に反映されます。ブラウザでページを再読み込みする必要がないため、快適に開発が進められるでしょう。


バックエンドサーバは`-r`オプションを指定したことでビルドが完了すると自動的に再読み込みされますが、ブラウザで再読み込みしないと修正後のページを確認できません。HMR はフロントエンド向けの機能だからです。

そのため、生成された _vite.config.js_ は _lib_ ディレクトリのライブラリ（`.so`、`.dylib`、`.dll`）を監視し、変更があったらページをフルリロードさせます。

Vite 開発サーバはポート 5173 を使用します。変更する場合は、_vite.config.js_ の `port` と _config/development.ini_ の `Vite.DevServerUrl` を修正してください。

これによって、バックエンドは make コマンドでビルドが正常に完了すると、約1秒後にブラウザ画面に反映されます。サーバがバックエンドアプリケーションの読み込みを完了するのに少し時間がかかるため、ページフルリロードのトリガーはその1秒後に発火させています。


## リリース版起動

リリース版では Vueファイルは全て JavaScript ファイルに変換し、 _public_ ディレクトリに置く必要があります。生成された _vite.config.js_ の _build_ エントリは、そのように設定されています。バックエンドサーバが JavaScript のファイル名を識別するために必要な manifest ファイルも生成されます。

サーバを起動する前に、フロントエンドのコードをビルドして、JavaScript に変換します。フロントエンドを修正したときは、再度ビルドしてからサーバを再起動してください。

```
 $ cd frontend
 $ yarn build
```

データベース情報を database.ini の _product_ エントリーに設定しておきます。その後、正式版で動作を確認しましょう。`-d`オプションを指定すると、バックエンドサーバをバックグラウンドで起動できます。Vite 開発サーバは必要ないので停止しておきます（Ctrl + c）。
```
 $ cd blogapp
 $ treefrog -p 80 -e product -d

 （停止する場合）
 $ treefrog -k stop
```

※ OS によって80番ポートで起動するためにはルート権限が必要な場合があります。その場合は sudo コマンドとともに実行します。同様に、停止する場合も sudo コマンドとともに実行します。

[http://localhost/blog](http://localhost/blog){:target="_blank"} にアクセスすると、 _public/assets_ ディレクトリにある JavaScript が使用され、開発モードと同じ動作をしていることを確認できます。

ちなみに、リリース版では HMR は作動しません。
