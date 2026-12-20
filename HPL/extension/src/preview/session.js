const fs = require("node:fs/promises");
const path = require("node:path");
const { stop_process, compile_application, launch_application } = require("./processes");

// ====== create_session ====== //
async function create_session(options) {
  const directory = await fs.mkdtemp(path.join(options.toolchain, "build", "preview_"));
  return { ...options, directory, compiler: path.join(options.toolchain, "build", "hplc_self.exe"),
    project: path.dirname(options.entry), generation: 0, pending: false, stopped: false, disposables: [] };
}

// ====== notify_status ====== //
function notify_status(session, state, detail) {
  if (typeof session.onStatus === "function") session.onStatus(state, detail);
}

// ====== remove_generation ====== //
async function remove_generation(executable) {
  if (!executable) return;
  await Promise.all([executable, `${executable}.ll`].map(filename => fs.rm(filename, { force: true })));
}

// ====== rebuild_session ====== //
async function rebuild_session(session) {
  session.pending = true;
  if (session.building || session.stopped) return;
  session.building = run_builds(session).catch(error => {
    notify_status(session, "error", error.message);
    session.output.appendLine(error.message);
  });
  await session.building;
  session.building = undefined;
}

// ====== run_builds ====== //
async function run_builds(session) {
  while (session.pending && !session.stopped) {
    session.pending = false;
    const generation = ++session.generation;
    const executable = path.join(session.directory, `preview_${generation}.exe`);
    const started_at = Date.now();
    notify_status(session, "building", `gen ${generation}`);
    session.output.appendLine(`Compilazione ${generation}: ${session.entry}`);
    const valid = await compile_application(session, executable);
    if (!valid || session.stopped) {
      await remove_generation(executable);
      if (!session.stopped) notify_status(session, "error", `compilazione ${generation} fallita`);
      continue;
    }
    const elapsed_ms = Date.now() - started_at;
    await replace_application(session, executable, elapsed_ms);
  }
}

// ====== replace_application ====== //
async function replace_application(session, executable, elapsed_ms) {
  let next;
  const on_exit = (child, code) => {
    if (session.stopped || session.application !== child) return;
    session.application = undefined;
    session.output.appendLine(`Preview chiusa (exit ${code ?? "?"}).`);
    if (typeof session.onClosed === "function") session.onClosed(session, code);
  };
  try { next = await launch_application(session, executable, on_exit); }
  catch (error) { await remove_generation(executable); throw error; }
  if (session.stopped) { await stop_process(next); return; }
  const previous = session.application;
  const previous_exe = session.executable;
  session.application = next;
  session.executable = executable;
  await stop_process(previous);
  await remove_generation(previous_exe);
  notify_status(session, "running", `${elapsed_ms}ms`);
  session.output.appendLine(`Preview aggiornata (${session.generation}, ${elapsed_ms}ms).`);
}

// ====== schedule_rebuild ====== //
function schedule_rebuild(session) {
  if (session.stopped) return;
  clearTimeout(session.timer);
  session.timer = setTimeout(() => rebuild_session(session), 300);
}

// ====== stop_session ====== //
async function stop_session(session) {
  session.stopped = true;
  clearTimeout(session.timer);
  for (const disposable of session.disposables) disposable.dispose();
  await stop_process(session.compilerProcess);
  await session.building;
  await stop_process(session.application);
  await fs.rm(session.directory, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}

module.exports = { create_session, rebuild_session, schedule_rebuild, stop_session };
