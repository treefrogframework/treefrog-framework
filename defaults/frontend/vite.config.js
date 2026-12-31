import { existsSync, watch } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'

// URL of the development server. If you change it, change Vite.DevServerUrl in
// config/development.ini too.
const port = 5173
const origin = `http://localhost:${port}`

// Reloads the browser when the C++ libraries of the application are rebuilt
const treefrogWatcher = {
  name: 'treefrog-watcher',
  configureServer(server) {
    const libDir = fileURLToPath(new URL('../lib', import.meta.url))
    if (!existsSync(libDir)) {
      return
    }

    let timer = null
    const watcher = watch(libDir, (event, file) => {
      if (/\.(so|dylib|dll)$/.test(file ?? '') && !timer) {
        // Wait until the TreeFrog server loads the new libraries
        timer = setTimeout(() => {
          server.ws.send({ type: 'full-reload', path: '*' })
          timer = null
        }, 1000)
      }
    })
    server.httpServer?.once('close', () => watcher.close())
  },
}

// https://vite.dev/config/
export default defineConfig({
  plugins: [vue(), treefrogWatcher],
  server: {
    port,
    strictPort: true,
    origin,
  },
  build: {
    manifest: true,  // TreeFrog finds the built files by the manifest
    outDir: '../public',
    emptyOutDir: false,  // keep the other files in public/
    rollupOptions: {
      input: 'src/main.js',
    },
  },
})
