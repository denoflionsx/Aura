// The web build under Node (stage 1, docs/web.md): the process's environment as the program's, so
// IMOQ_* variables reach getenv (Emscripten otherwise gives programs a made-up environment).
Module.preRun = Module.preRun || [];
Module.preRun.push(() => {
    if (typeof process === 'object' && process.env) {
        Object.assign(ENV, process.env);
    }
});
