declare module '*.wasm?url' { const url: string; export default url; }
/* Ce que Vite sait faire à la construction, et rien de plus. */
interface ImportMeta { glob<T>(pattern: string, options: { query: string; import: string; eager: true }): Record<string, T> }
