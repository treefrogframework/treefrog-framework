---
title: Vite + Vue
page_id: "070.015"
---

## Vite + Vue

Vite is a high-speed build tool for frontend development, created by the author of Vue.js. Since Vite itself is just a build tool, it is typically used in combination with frontend frameworks such as Vue.js or React.

When using a frontend framework, web applications are generally structured in either an SPA (Single Page Application) or MPA (Multi Page Application) style.

TreeFrog supports generating scaffolding for Vite+Vue in an MPA style. In this case, the responsibilities of the frontend and backend are divided as follows.

<div class="table-div" markdown="1">

| Side      | Role            |
| --------- | --------------- |
| Frontend  | UI、HTML/CSS-based page layout and animations |
| Backend   | Request handling, page transitions, database access, and business logic |

</div><br>

The MPA style, in which each page has an independent structure, is relatively simple and thus well-suited for small to medium-sized websites.


## Generate an application skeleton for Vite + Vue

First, read through the [tutorial](/en/user-guide/tutorial/index.html){:target="_blank"} to get a general understanding of the workflow. In the following steps, we will create a Vite+Vue skeleton named blogapp, just like in the tutorial. Node.js and Yarn are required, so please make sure they are installed in advance. If Yarn isn't installed, the `tspawn new` command in the next step stops without creating anything.

When generating the application, specify the `--template` option. The frontend source code is created in the _frontend_ directory by the `yarn create vite` command, which `tspawn` executes. It then installs the required modules by the `yarn` command. A network connection is required.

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

If the modules can't be installed, a warning is shown. In that case, or if _frontend/node_modules_ doesn't exist in source code obtained from a repository such as Git, run `yarn` once in the _frontend_ directory.

The files _src/main.js_ and _vite.config.js_ are those for TreeFrog. The other files in the _frontend_ directory may contain unnecessary code, such as _App.vue_ and _HelloWorld.vue_, so feel free to modify or remove them as needed.

Before proceeding to scaffold generation, please ensure that the database has been properly configured (as specified in _config/database.ini_ ) and that all necessary tables have been created in accordance with the tutorial instructions.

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

As the last message says, the commands of Vite are required to display the pages. Run them in the _frontend_ directory. The details are described later.

<div class="table-div" markdown="1">

| How to start | Required command |
| ------------ | ---------------- |
| Development mode (`treefrog -e dev -r`) | Run `yarn dev` and keep it running during development |
| Production version | Run `yarn build` before starting the server |

</div><br>

Along with the ERB files, Vue files have also been generated. _Blog.ts_ defines the TypeScript type of the data passed to them, which is made from the columns of the table. You don't need to install TypeScript for the build.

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

After adding, removing or changing columns of the table, run `tspawn scaffold` again. In the _frontend_ directory, it updates only _Blog.ts_; don't edit this file, because it is overwritten without asking. Existing Vue files are not changed and are shown as `skipped`, so edit them yourself according to _Blog.ts_. To generate a Vue file again, delete it before running the command. `tspawn model` also updates _Blog.ts_ if it exists.

```
  updated   frontend/src/types/Blog.ts
  skipped   frontend/src/components/BlogIndex.vue
  skipped   frontend/src/components/BlogShow.vue
  skipped   frontend/src/components/BlogCreate.vue
  skipped   frontend/src/components/BlogSave.vue
```

Let us take a look at index.erb.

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

In this example, the entry point is main.js. `viteTags()` outputs the tags that load it. When the server runs with `-e dev`, the file is loaded from the Vite development server (`Vite.DevServerUrl` in _config/development.ini_); otherwise the JavaScript and CSS files built by Vite are loaded.

`vueComponent()` outputs the following two elements. The frontend application is injected into the `<div>` element, and the data is written in JSON format within the `<script>` element. The character `<` in the data is output as `\u003C`, so a string such as `</script>` in the data does not end the tag.

```
<div data-vue-component="BlogIndex"></div>
<script id="BlogIndex-props" type="application/json">{"items":[ ... ]}</script>
```

The generated _src/main.js_ passes the JSON data and launches the frontend application as follows. If you created the application with an older version, edit the file manually.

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

As shown above, data passed from the backend to the frontend is embedded directly into the HTML in JSON format and is provided as an argument when launching the frontend application using the createApp function. Conversely, passing data from the frontend to the backend follows the standard HTML approach - by submitting form data via a POST request. In an MPA architecture, data can be exchanged across many pages without the need for Web APIs.

## Run in development mode

Build the C++ code by following the steps provided in the tutorial. Once the build is complete, launch the backend server in development mode.

In the following example, the `-r` option enables automatic reloading - when the C++ code is modified and rebuilt, the backend application is reloaded automatically without requiring a server restart. The `-r` option isn't available on Windows, so omit it there. Additionally, specifying the `-e dev` option applies the settings defined under the dev section in _database.ini_.
```
 $ treefrog -e dev -r
  (To stop the server, press Ctrl + C)
```

In a separate terminal, start the Vite development server. **It is required in development mode, so keep it running while using `treefrog -e dev -r`**, because the JavaScript loaded from it displays the pages. Without it, the pages are blank.

The Vite development server also allows frontend changes to be reflected immediately and automatically through Hot Module Replacement (HMR), eliminating the need to manually reload the browser - an extremely convenient feature. However, note that the Vite development server is intended for use during development only and is not required in the production version.

```
 $ cd frontend
 $ yarn dev
```

The `treefrog` command outputs a message to the terminal and _log/treefrog.log_ when it can connect to the Vite development server, and a warning if it can't within about 5 seconds after the startup. With the `-d` option, they are output only to the log file.

```
 TreeFrog application servers started up. port:8800 MPM:thread environment:dev
 Vite development server is not running: http://localhost:5173  Run `yarn dev` in the directory 'frontend'.
 Connected to the Vite development server: http://localhost:5173
```

The URL to connect to can be specified by `Vite.DevServerUrl` in _config/development.ini_. It is also used in the tag that `viteTags()` outputs. If it isn't specified, it is `http://localhost:5173`.

```
Vite.DevServerUrl=http://localhost:5173
```

When you access [http://localhost:8800/blog](http://localhost:8800/blog){:target="_blank"}, the basic CRUD operations should be functioning properly. Thanks to Vite’s capabilities, any changes made to the frontend are reflected immediately upon saving, without the need to manually reload the browser, making development smooth and efficient.

The backend server, when launched with the `-r` option, is automatically reloaded upon completion of a rebuild. However, the updated page will not be visible in the browser unless it is manually reloaded, as HMR (Hot Module Replacement) is a feature designed for the frontend.

For this reason, the generated _vite.config.js_ watches the libraries (`.so`, `.dylib` or `.dll`) in the _lib_ directory and triggers a full reload of the page when a change is detected.

The Vite development server uses port 5173. To change it, modify `port` in _vite.config.js_ and `Vite.DevServerUrl` in _config/development.ini_.

As a result, once the backend is successfully built using the make command, the changes are reflected in the browser approximately one second later. Since the server takes a short amount of time to complete loading the backend application, the page reload is triggered a full page reload one second after the build finishes.

## Start the production version

In the production version, all Vue files must be converted into JavaScript files and placed in the _public_ directory. The `build` entry in the generated _vite.config.js_ is set up for it. It generates a manifest file, which is required because the backend server needs to identify the JavaScript filenames.

Before starting the server, build the frontend code and convert it into JavaScript. After changing the frontend, build it again and restart the server.

```
 $ cd frontend
 $ yarn build
```

Configure the database settings under the _product_ entry in database.ini. After that, verify that it works as expected. By specifying the `-d` option, the backend server can be launched in the background. Since the Vite development server is not required in the production environment, it should be stopped, using Ctrl + c.

```
 $ cd blogapp
 $ treefrog -p 80 -e product -d

 （To stop the application）
 $ treefrog -k stop
```

On some operating systems, root privileges are required to start the application on port 80. In such cases, run the command with sudo. Similarly, stopping the application may also require sudo.

When you access [http://localhost/blog](http://localhost/blog){:target="_blank"}, the JavaScript files located in the _public/assets_ directory are used, and you can confirm that the application behaves the same as in development mode.

Note that HMR is not active in the production version.

