---
title: URLルーティング
page_id: "050.030"
---

## URLルーティング

URLルーティングとは、リクエストされた URL に対して呼び出すアクションを決定する仕組みのことです。ブラウザからリクエストを受け取ると、このルーティングルールに該当するURLかどうかチェックされ、該当すれば定義したアクションが呼び出されます。該当しなければ、デフォルトのルールによるアクションが呼び出されます。

繰り返しになりますが、デフォルトのルールは次のとおりでした。

```
 /コントローラ名/アクション名/引数１/引数２/...
```

では、ルーティングルールをカスタマイズしてみましょう。<br>
ルーティングの定義は config/routes.cfg に記述します。１つのエントリは、１行でディレクティブ、パス、アクションを並べて書きます。 ディレクティブは *get*, *head*, *post*, *put*, *patch*, *delete*, *query*, *options* と、すべてのメソッドを意味する *match* の中から1つ選択します。<br>
なお、# ではじまる行はコメント行と見なされます。

例えば、次のように書きます。

```
 match  /index  Merge.index
```

この場合には、ブラウザから /index とリクエストされたら、POSTメソッドかGETメソッドか関係なしにMerge コントローラの index アクションに受け渡します。

次に、get ディレクティブを定義した場合です。

```
 get  /index  Merge.index
```

この場合では、GET メソッドで /index がリクエストされた時だけ、ルーティングを実施します。 POST メソッドでリクエストされた場合は、このルートではアクションに受け渡しません。

同様に、post ディレクティブを指定した場合は、POST メソッドのリクエストのみ有効です。GETメソッドのリクエストは受け渡しません。

```
 post  /index  Merge.index
```

次は、アクションに引数を渡す方法についてです。ルーティングルールとして次のエントリを定義したとします。":params"というキーワードがポイントです。

```
 get  /search/:params  Searcher.search
```

この場合には、GETメソッドで /search/foo がリクエストされたら、Searcher コントローラの引数を１つ持つ search アクションが呼び出されます。その引数には "foo" が渡されます。<br>
同様に、/search/foo/bar がリクエストされたら、引数を２つ持つ search アクションが呼び出されます。第１引数、第２引数にはそれぞれ "foo"、"bar" が渡されます。

```
 /search/foo     ->  SearcherController の search("foo");
 /search/foo/bar ->  SearcherController の search("foo", "bar");
```

## HTTPメソッド

- **HEAD**：GET と同じアクションに受け渡し、レスポンスのヘッダだけを送信します。別のアクションを呼び出したいときだけ、*head* のルートを書いてください。
- **QUERY**（[RFC 10008](https://www.rfc-editor.org/rfc/rfc10008.html)）：検索条件をリクエストボディで受け取る検索のためのメソッドです。GET と同じく安全なメソッドなので、CSRF トークンは検査されません。アクションの中でデータを変更しないでください。検索条件の書式は RFC でもフレームワークでも定めていないので、アプリケーションで決めてください。`Content-Type` ヘッダのないリクエストは、400（Bad Request）で拒否されます。
- **OPTIONS**：ステータスコード 204（No Content）で応答し、ルートにあるメソッドを `Allow` ヘッダに入れます。別の応答をしたいときは、*options* のルートを書いてください。

パスがルートにあってもメソッドがない場合は、405（Method Not Allowed）と `Allow` ヘッダで応答します。

```
$ curl -i -X DELETE http://localhost:8800/search/foo
HTTP/1.1 405 Method Not Allowed
Allow: GET, HEAD, OPTIONS
  :
```

ただし、デフォルトのルールによるアクションや静的ファイルがその URL にあれば、そちらが使われます。例えば、`/blog/create` に *post* のルートしかなくても、GET で `/blog/create` をリクエストすると Blog コントローラの create アクションが呼び出されます。特定のメソッドだけで呼び出したいアクションでは、アクションの中で `request().method()` を確認してください。

## 引数に使える文字

アクションの引数は、パスを `/` で分割した後にデコードされます。たとえば `/blog/show/a%2Fb` では、`a/b` が1つの引数として渡されます。`url()` と `urla()` は引数をエンコードするので、あらかじめエンコードしないでください。

<span style="color: #b22222">**引数には `/` や `..` が含まれることがあります。**</span> ファイル名として使う場合は、必ず事前に検査してください。検査しないと、別のディレクトリのファイルを読まれるおそれがあります。

## ルーティングの表示

アプリをビルドした後に次のコマンドを実行することで、現在のルーティング情報を確認できます。
```
 $ treefrog --show-routes
 Available controllers:
   match   /blog/index  ->  blogcontroller.index()
   match   /blog/show/:param  ->  blogcontroller.show(id)
   match   /blog/create  ->  blogcontroller.create()
   match   /blog/save/:param  ->  blogcontroller.save(id)
   match   /blog/remove/:param  ->  blogcontroller.remove(id)
```
