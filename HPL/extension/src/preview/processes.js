const { spawn } = require("node:child_process");
const path = require("node:path");

const MAX_APP_OUTPUT_CHARS = 256 * 1024;
const STOP_TIMEOUT_MS = 3000;

// ====== stop_process ====== //
async function stop_process(child) {
  if (!child || child.exitCode !== null || child.signalCode !== null) return;
  await new Promise(resolve => {
    const fallback = setTimeout(resolve, STOP_TIMEOUT_MS);
    child.once("close", () => {
      clearTimeout(fallback);
      resolve();
    });
    terminate_process(child);
  });
}

// ====== terminate_process ====== //
function terminate_process(child) {
  if (process.platform !== "win32") { child.kill(); return; }
  const executable = path.join(process.env.SystemRoot || "C:/Windows", "System32", "taskkill.exe");
  const killer = spawn(executable, ["/PID", String(child.pid), "/T", "/F"], {
    shell: false, windowsHide: true, stdio: "ignore"
  });
  killer.once("error", () => child.kill());
  killer.once("close", () => { if (child.exitCode === null && child.signalCode === null) child.kill(); });
}

// ====== compile_application ====== //
function compile_application(session, executable) {
  return new Promise(resolve => {
    const child = spawn(session.compiler, ["build", session.entry, executable], {
      cwd: session.toolchain, shell: false, windowsHide: true
    });
    session.compilerProcess = child;
    const timeout = setTimeout(() => {
      session.output.appendLine("Compilazione interrotta dopo 120 secondi.");
      terminate_process(child);
    }, 120000);
    child.stdout.on("data", chunk => session.output.append(chunk.toString()));
    child.stderr.on("data", chunk => session.output.append(chunk.toString()));
    child.once("error", error => session.output.appendLine(error.message));
    child.once("close", code => {
      clearTimeout(timeout);
      session.compilerProcess = undefined;
      resolve(code === 0);
    });
  });
}

// ====== launch_application ====== //
function launch_application(session, executable, on_exit) {
  return new Promise((resolve, reject) => {
    const child = spawn(executable, [], { cwd: session.project, shell: false, stdio: ["ignore", "pipe", "pipe"] });
    let captured_chars = 0;
    let truncated_reported = false;
    const forward = chunk => {
      if (!session.output || typeof session.output.append !== "function") return;
      const text = chunk.toString();
      if (captured_chars >= MAX_APP_OUTPUT_CHARS) {
        if (!truncated_reported) {
          truncated_reported = true;
          session.output.appendLine("[output preview troncato oltre il limite]");
        }
        return;
      }
      const remaining = MAX_APP_OUTPUT_CHARS - captured_chars;
      captured_chars += text.length;
      session.output.append(text.slice(0, remaining));
    };
    child.stdout?.on("data", forward);
    child.stderr?.on("data", forward);
    child.once("error", reject);
    child.once("close", code => { if (on_exit) on_exit(child, code); });
    child.once("spawn", () => resolve(child));
  });
}

module.exports = { stop_process, compile_application, launch_application };
