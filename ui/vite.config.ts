import react from "@vitejs/plugin-react";
import { defineConfig } from "vite";

// One classic script and one stylesheet with fixed names: the plugin embeds
// both, and module scripts are not loadable from every WebView's custom scheme.
export default defineConfig({
  plugins: [
    react(),
    {
      name: "classic-script",
      enforce: "post",
      transformIndexHtml: (html) =>
        html.replace(/<script type="module" crossorigin/g, "<script defer").replace(/<link rel="stylesheet" crossorigin/g, '<link rel="stylesheet"').replace(" ws:", ""),
      apply: "build",
    },
  ],
  base: "./",
  esbuild: { charset: "ascii" },
  build: {
    outDir: "dist",
    modulePreload: false,
    cssCodeSplit: false,
    rollupOptions: { output: { format: "iife", entryFileNames: "app.js", assetFileNames: "app[extname]" } },
  },
});
