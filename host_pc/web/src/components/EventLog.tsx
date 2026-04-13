/**
 * @file EventLog.tsx
 * @brief 仅订阅 logStore，日志刷新不触发主界面重渲染
 */

import { useSyncExternalStore } from "react";
import { getLogSnapshot, getServerLogSnapshot, subscribeLog } from "../logStore";

export function EventLog(): React.ReactElement {
  const log = useSyncExternalStore(subscribeLog, getLogSnapshot, getServerLogSnapshot);

  return (
    <section className="card log-card">
      <h2>日志</h2>
      <div className="log-box">
        {log.length === 0 ? (
          <div className="log-line" style={{ color: "var(--muted)" }}>
            就绪。
          </div>
        ) : (
          log.map((line, i) => (
            <div key={i} className="log-line">
              {line}
            </div>
          ))
        )}
      </div>
    </section>
  );
}
