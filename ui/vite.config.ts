import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

// Built bundle is embedded into the JUCE WebView (plugin/src/bridge).
// Relative base so the plugin can serve it from a resource directory.
export default defineConfig({
  plugins: [react()],
  base: "./",
  build: { outDir: "dist" },
});
