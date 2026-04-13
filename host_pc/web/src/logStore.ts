/**
 * @file logStore.ts
 * @brief 日志外部存储 + useSyncExternalStore，避免整页随每条日志重绘
 */

let logLines: string[] = [];
const listeners = new Set<() => void>();

function emit(): void {
  for (const l of listeners) {
    l();
  }
}

export function subscribeLog(onStoreChange: () => void): () => void {
  listeners.add(onStoreChange);
  return () => listeners.delete(onStoreChange);
}

export function getLogSnapshot(): string[] {
  return logLines;
}

export function getServerLogSnapshot(): string[] {
  return [];
}

/**
 * @brief 追加一行日志（任意位置调用，仅订阅日志的组件会重渲染）
 */
export function appendLog(line: string): void {
  const ts = new Date().toLocaleTimeString();
  logLines = [...logLines.slice(-400), `[${ts}] ${line}`];
  emit();
}
