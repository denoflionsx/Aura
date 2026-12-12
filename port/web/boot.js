// The browser build's runtime worker (docs/web.md). The page starts it and sends the player's files
// and its canvas; it becomes Emscripten's main thread (main() itself runs on a pthread), so file
// access from every thread comes here, where WORKERFS can read the 6.5 GB base.zip a slice at a time
// (FileReaderSync: workers only). Saves and imoq.ini live in /save, kept in IndexedDB (IDBFS).
//
// It also draws, each animation frame: with WebGPU (stage 3) the WebGPU renderer draws the game's
// scene records (imoq_web_render_tick); without it, the software frames the game publishes go to a
// 2D canvas. A canvas keeps the first kind of context it's given, so the choice is made once, here.
'use strict';

// The layout of host_web.cpp's WebShared, in 32-bit words.
const W_SEQ = 0, W_WIDTH = 1, W_HEIGHT = 2, W_PIXELS = 5, W_STRIDE = 6, W_ASPECT = 7, W_GAME_FRAMES = 11, W_BUSY = 12;

function log(text) {
    postMessage({ log: String(text) });
}

// /save/<path>, making the folders on the way.
function writeSave(path, bytes) {
    let dir = '/save';
    const parts = path.split('/').filter(p => p.length);
    for (let i = 0; i < parts.length - 1; i++) {
        dir += '/' + parts[i];
        try {
            FS.mkdir(dir);
        } catch (e) {
            // (there already)
        }
    }
    FS.writeFile('/save/' + parts.join('/'), bytes);
}

function persist(done) {
    FS.syncfs(false, err => {
        if (err) {
            log('[web] could not keep the saves: ' + err);
        }
        if (done) {
            done();
        }
    });
}

// What IndexedDB says to opening the saves' database (IDBFS names it after the mount point)
function probeIndexedDB() {
    try {
        const req = indexedDB.open('/save');
        req.onsuccess = () => { log('[web] IndexedDB: opened'); req.result.close(); };
        req.onerror = () => log('[web] IndexedDB: error ' + (req.error && req.error.message));
        req.onblocked = () => log('[web] IndexedDB: blocked (another copy of the page has the saves open?)');
    } catch (e) {
        log('[web] IndexedDB: ' + e);
    }
}

// ---- The game data kept in this browser (/store) ----
//
// Built once from the player's four disc images (the native builder in main.cpp writes
// /store/base.zip), then read from there at every start, so no file needs choosing again. It lives
// in the Origin Private File System, whose files a worker reads and writes synchronously through
// access handles, as Emscripten's file calls need; but opening a handle is asynchronous, so a pool
// of them is opened before the runtime starts and STOREFS maps the game's paths onto them, with
// manifest.json saying which path each holds. Creating, renaming and removing a file are then just
// changes to that map. The game data needs four at once at most (base.zip, its .tmp, and the two
// voice streams built on the way); the pool has 16.
const STORE_SLOTS = 16;
const store = { ready: false, manifest: null, slots: [], files: {}, dirs: [], root: null, sharedIO: true };

async function openStore() {
    if (!navigator.storage || !navigator.storage.getDirectory) {
        log('[web] this browser has no storage for the game data (OPFS)');
        return false;
    }
    // (after a restart the old runtime's handles close a moment after it ends: tried again a while)
    for (let attempt = 0; attempt < 20; attempt++) {
        if (await openStoreOnce(attempt === 19)) {
            return true;
        }
        if (attempt === 0) {
            log('[web] the game data storage is busy: trying again');
        }
        await new Promise(r => setTimeout(r, 250));
    }
    return false;
}

async function openStoreOnce(last) {
    store.slots = [];
    store.manifest = null;
    try {
        const root = await navigator.storage.getDirectory();
        const dir = await root.getDirectoryHandle('imoq-store', { create: true });
        const open = async name => (await dir.getFileHandle(name, { create: true })).createSyncAccessHandle();
        store.manifest = await open('manifest.json');
        for (let i = 0; i < STORE_SLOTS; i++) {
            store.slots.push(await open('slot' + i));
        }
        const size = store.manifest.getSize();
        let m = {};
        if (size) {
            const bytes = new Uint8Array(size);
            store.manifest.read(bytes, { at: 0 });
            try {
                m = JSON.parse(new TextDecoder().decode(bytes));
            } catch (e) {
                log('[web] the game data storage\'s list was unreadable: starting it again');
            }
        }
        store.files = m.files || {};
        store.dirs = m.dirs || [];
        // (a slot no path holds is emptied: what a build cut short left)
        const used = new Set(Object.values(store.files));
        store.slots.forEach((h, i) => { if (!used.has(i) && h.getSize()) h.truncate(0); });
        store.ready = true;
        return true;
    } catch (e) {
        // (another tab with the game open holds the handles)
        if (last) {
            log('[web] the game data storage is unavailable (' + describe(e) + '); is the game open in another tab?');
        }
        for (const h of [store.manifest, ...store.slots]) {
            try { if (h) h.close(); } catch (e2) { /* (already closed) */ }
        }
        store.slots = [];
        return false;
    }
}

const E_NOENT = 44, E_EXIST = 20, E_NOTEMPTY = 55, E_NOSPC = 51, E_PERM = 63, E_INVAL = 28, E_IO = 29;

function storeError(e) {
    if (e instanceof FS.ErrnoError) {
        return e;
    }
    log('[web] game data storage: ' + describe(e));
    return new FS.ErrnoError(e && e.name === 'QuotaExceededError' ? E_NOSPC : E_IO);
}

// A slot's bytes to or from the wasm memory (shared: copied through a buffer of its own where the
// browser's handles won't take shared memory).
function slotIO(handle, write, view, at) {
    if (store.sharedIO) {
        try {
            return write ? handle.write(view, { at }) : handle.read(view, { at });
        } catch (e) {
            if (!(e instanceof TypeError)) {
                throw e;
            }
            store.sharedIO = false;
        }
    }
    const tmp = new Uint8Array(view.length);
    if (write) {
        tmp.set(view);
        return handle.write(tmp, { at });
    }
    const n = handle.read(tmp, { at });
    view.set(tmp.subarray(0, n));
    return n;
}

function storeWalk(visit) {
    (function walk(node, path) {
        for (const name of Object.keys(node.contents)) {
            const child = node.contents[name];
            visit(child, path + '/' + name);
            if (FS.isDir(child.mode)) {
                walk(child, path + '/' + name);
            }
        }
    })(store.root, '');
}

function saveStoreManifest() {
    const files = {}, dirs = [];
    storeWalk((node, path) => {
        if (FS.isDir(node.mode)) {
            dirs.push(path);
        } else if (node.slot >= 0) {
            files[path] = node.slot;
        }
    });
    const bytes = new TextEncoder().encode(JSON.stringify({ files, dirs }));
    store.manifest.truncate(0);
    store.manifest.write(bytes, { at: 0 });
    store.manifest.flush();
}

function freeStoreSlot() {
    const used = new Set();
    storeWalk(node => { if (node.slot >= 0) used.add(node.slot); });
    for (let i = 0; i < store.slots.length; i++) {
        if (!used.has(i)) {
            return i;
        }
    }
    log('[web] game data storage: every file slot is in use');
    throw new FS.ErrnoError(E_NOSPC);
}

const STOREFS = {
    DIR_MODE: 16895,
    FILE_MODE: 33206,
    mount() {
        return STOREFS.createNode(null, '/', STOREFS.DIR_MODE);
    },
    // The kept folders and files, once mounted (nodes made inside mount() would have no mount).
    populate(root) {
        store.root = root;
        const dirOf = path => {
            let node = root;
            for (const part of path.split('/').filter(x => x)) {
                node = node.contents[part] || STOREFS.createNode(node, part, STOREFS.DIR_MODE);
            }
            return node;
        };
        for (const d of store.dirs) {
            dirOf(d);
        }
        for (const path of Object.keys(store.files)) {
            const parts = path.split('/').filter(x => x);
            const node = STOREFS.createNode(dirOf(parts.slice(0, -1).join('/')), parts[parts.length - 1], STOREFS.FILE_MODE);
            node.slot = store.files[path];
            node.size = store.slots[node.slot].getSize();
        }
    },
    createNode(parent, name, mode) {
        const node = FS.createNode(parent, name, mode, 0);
        node.node_ops = STOREFS.node_ops;
        node.stream_ops = STOREFS.stream_ops;
        node.atime = node.mtime = node.ctime = Date.now();
        if (FS.isDir(mode)) {
            node.contents = {};
            node.size = 4096;
        } else {
            node.slot = -1;
            node.size = 0;
        }
        if (parent) {
            parent.contents[name] = node;
        }
        return node;
    },
    node_ops: {
        getattr(node) {
            return {
                dev: 1, ino: node.id, mode: node.mode, nlink: 1, uid: 0, gid: 0, rdev: 0, size: node.size,
                atime: new Date(node.atime), mtime: new Date(node.mtime), ctime: new Date(node.ctime),
                blksize: 4096, blocks: Math.ceil(node.size / 4096),
            };
        },
        setattr(node, attr) {
            for (const key of ['mode', 'atime', 'mtime', 'ctime']) {
                if (attr[key] != null) {
                    node[key] = attr[key];
                }
            }
            if (attr.size !== undefined && !FS.isDir(node.mode)) {
                try {
                    store.slots[node.slot].truncate(attr.size);
                } catch (e) {
                    throw storeError(e);
                }
                node.size = attr.size;
            }
        },
        lookup() {
            throw new FS.ErrnoError(E_NOENT);
        },
        mknod(parent, name, mode) {
            const node = STOREFS.createNode(parent, name, mode);
            if (!FS.isDir(mode)) {
                try {
                    node.slot = freeStoreSlot();
                    store.slots[node.slot].truncate(0);
                } catch (e) {
                    delete parent.contents[name];
                    FS.hashRemoveNode(node);
                    throw storeError(e);
                }
            }
            saveStoreManifest();
            return node;
        },
        rename(oldNode, newDir, newName) {
            let existing = null;
            try {
                existing = FS.lookupNode(newDir, newName);
            } catch (e) {
                // (nothing there)
            }
            if (existing) {
                if (FS.isDir(existing.mode)) {
                    if (Object.keys(existing.contents).length) {
                        throw new FS.ErrnoError(E_NOTEMPTY);
                    }
                } else if (existing.slot >= 0 && existing !== oldNode) {
                    store.slots[existing.slot].truncate(0);
                    existing.slot = -1;
                }
                FS.hashRemoveNode(existing);
            }
            delete oldNode.parent.contents[oldNode.name];
            newDir.contents[newName] = oldNode;
            oldNode.name = newName;
            newDir.ctime = newDir.mtime = Date.now();
            saveStoreManifest();
        },
        unlink(parent, name) {
            const node = parent.contents[name];
            if (node && node.slot >= 0) {
                store.slots[node.slot].truncate(0);
                node.slot = -1;
            }
            delete parent.contents[name];
            saveStoreManifest();
        },
        rmdir(parent, name) {
            const node = parent.contents[name];
            if (node && Object.keys(node.contents).length) {
                throw new FS.ErrnoError(E_NOTEMPTY);
            }
            delete parent.contents[name];
            saveStoreManifest();
        },
        readdir(node) {
            return ['.', '..', ...Object.keys(node.contents)];
        },
        symlink() {
            throw new FS.ErrnoError(E_PERM);
        },
    },
    stream_ops: {
        read(stream, buffer, offset, length, position) {
            const node = stream.node;
            if (position >= node.size || length <= 0) {
                return 0;
            }
            const n = Math.min(length, node.size - position);
            try {
                return slotIO(store.slots[node.slot], false, buffer.subarray(offset, offset + n), position);
            } catch (e) {
                throw storeError(e);
            }
        },
        write(stream, buffer, offset, length, position) {
            const node = stream.node;
            if (length <= 0) {
                return 0;
            }
            let n;
            try {
                n = slotIO(store.slots[node.slot], true, buffer.subarray(offset, offset + length), position);
            } catch (e) {
                throw storeError(e);
            }
            node.size = Math.max(node.size, position + n);
            node.mtime = Date.now();
            stream.storeDirty = true;
            return n;
        },
        llseek(stream, offset, whence) {
            let position = offset;
            if (whence === 1) {
                position += stream.position;
            } else if (whence === 2 && FS.isFile(stream.node.mode)) {
                position += stream.node.size;
            }
            if (position < 0) {
                throw new FS.ErrnoError(E_INVAL);
            }
            return position;
        },
        close(stream) {
            if (stream.storeDirty && stream.node.slot >= 0) {
                try {
                    store.slots[stream.node.slot].flush();
                } catch (e) {
                    log('[web] game data storage: ' + describe(e));
                }
            }
        },
    },
};

let canvas = null;
let gpu = null; // { bgra, unclippedDepth } once a device is made
let mode = null; // 'webgpu' or '2d', once the runtime is up
let sharedBase = 0;

// A WebGPU device for the renderer (Module.preinitializedWebGPUDevice: webgpu.h takes it from there).
async function setupGpu() {
    if (!navigator.gpu) {
        log('[web] no WebGPU in this browser: drawing software frames');
        return;
    }
    try {
        const adapter = await navigator.gpu.requestAdapter({ powerPreference: 'high-performance' });
        if (!adapter) {
            log('[web] no WebGPU adapter: drawing software frames');
            return;
        }
        const info = adapter.info || {};
        const unclippedDepth = adapter.features.has('depth-clip-control');
        const device = await adapter.requestDevice({ requiredFeatures: unclippedDepth ? ['depth-clip-control'] : [] });
        let errors = 0;
        device.onuncapturederror = e => {
            if (errors++ < 20) {
                log('[webgpu] ' + e.error.message);
            }
        };
        device.lost.then(i => log('[webgpu] device lost: ' + i.message));
        Module.preinitializedWebGPUDevice = device;
        Module.imoqCanvas = canvas;
        gpu = { bgra: navigator.gpu.getPreferredCanvasFormat() === 'bgra8unorm', unclippedDepth };
        log(`[web] WebGPU: ${[info.vendor, info.architecture, info.description].filter(x => x).join(' ') || 'adapter'}`);
    } catch (e) {
        log('[web] WebGPU failed (' + e + '): drawing software frames');
    }
}

// Each animation frame: one canvas frame.
let image = null, frame2d = null, frameCtx = null, ctx2d = null, shownSeq = 0, frames = 0, lastFps = 0, lastGameFrames = 0;
function draw2d() {
    const u32 = new Uint32Array(wasmMemory.buffer);
    const seq = Atomics.load(u32, sharedBase + W_SEQ);
    if (seq === shownSeq) {
        return false;
    }
    shownSeq = seq;
    const w = u32[sharedBase + W_WIDTH], h = u32[sharedBase + W_HEIGHT];
    if (!w || !h) {
        return false;
    }
    if (!image || image.width !== w || image.height !== h) {
        image = new ImageData(w, h);
        frame2d = new OffscreenCanvas(w, h);
        frameCtx = frame2d.getContext('2d');
    }
    const offset = sharedBase * 4 + u32[sharedBase + W_PIXELS] + (seq & 1) * u32[sharedBase + W_STRIDE];
    const dst = image.data;
    dst.set(new Uint8Array(u32.buffer, offset, w * h * 4));
    for (let i = 3; i < dst.length; i += 4) {
        dst[i] = 255; // (the GS's alpha isn't the picture's)
    }
    frameCtx.putImageData(image, 0, 0);
    // Scaled to the canvas in its own shape, bars around it (host_web.cpp maps the mouse the same way)
    const cw = canvas.width, ch = canvas.height;
    const aspect = new Float32Array(u32.buffer, (sharedBase + W_ASPECT) * 4, 1)[0] || w / h;
    let dw = cw, dh = ch;
    if (cw / ch > aspect) {
        dw = Math.round(ch * aspect);
    } else {
        dh = Math.round(cw / aspect);
    }
    ctx2d.fillStyle = '#000';
    ctx2d.fillRect(0, 0, cw, ch);
    ctx2d.imageSmoothingEnabled = true;
    ctx2d.drawImage(frame2d, (cw - dw) >> 1, (ch - dh) >> 1, dw, dh);
    return true;
}
// A long job's status (host_web.cpp's busy), to the page when it changes.
let busySeq = 0;
function relayBusy() {
    const u32 = new Uint32Array(wasmMemory.buffer);
    const at = sharedBase * 4 + u32[sharedBase + W_BUSY];
    const seq = Atomics.load(u32, at >> 2);
    if (seq === busySeq) {
        return;
    }
    busySeq = seq;
    const bytes = new Uint8Array(wasmMemory.buffer, at + 4, 508);
    const end = bytes.indexOf(0);
    postMessage({ busy: new TextDecoder().decode(bytes.slice(0, end < 0 ? bytes.length : end)) });
}

// A screenshot asked for by the page: the canvas as the next frame leaves it
let shotWanted = false;

function tick(now) {
    if (self.requestAnimationFrame) {
        requestAnimationFrame(tick);
    } else {
        setTimeout(() => tick(performance.now()), 16);
    }
    relayBusy();
    if (mode === 'webgpu') {
        _imoq_web_render_tick(canvas.width, canvas.height);
        frames++;
    } else if (draw2d()) {
        frames++;
    }
    if (shotWanted && mode && mode !== 'none') {
        // (in the task that drew it: a WebGPU canvas's picture is only readable until it's shown)
        shotWanted = false;
        canvas.convertToBlob({ type: 'image/png' }).then(
            blob => postMessage({ screenshot: blob }),
            e => log('[web] could not take the screenshot: ' + describe(e)));
    }
    now = now || performance.now();
    if (!lastFps) {
        lastFps = now;
    } else if (now - lastFps >= 1000) {
        const gameFrames = Atomics.load(new Uint32Array(wasmMemory.buffer), sharedBase + W_GAME_FRAMES);
        postMessage({ fps: frames * 1000 / (now - lastFps), gameFps: ((gameFrames - lastGameFrames) >>> 0) * 1000 / (now - lastFps), renderer: mode });
        lastGameFrames = gameFrames;
        frames = 0;
        lastFps = now;
    }
}

self.onmessage = event => {
    const msg = event.data;
    if (msg.persist) {
        persist(() => postMessage({ persisted: true }));
        return;
    }
    if (msg.screenshot) {
        shotWanted = true;
        return;
    }
    if (msg.resize) {
        // (the canvas's size on the page, in device pixels: drawn at it, and the game's view takes its shape)
        if (canvas && mode && msg.resize.w > 0 && msg.resize.h > 0) {
            canvas.width = msg.resize.w;
            canvas.height = msg.resize.h;
            _imoq_web_canvas_size(msg.resize.w, msg.resize.h, Math.round((msg.resize.dpr || 1) * 1000));
            shownSeq = 0; // (2D: drawn again at the new size)
        }
        return;
    }
    if (!msg.start) {
        return;
    }
    const { base, baseUrl, isos, languageDiscs = [], memcard, mods, args, useGpu } = msg.start;
    canvas = msg.start.canvas;
    const pageSize = msg.start.size;
    chooseGameData(base, baseUrl, isos).then(gameArgs => {
        if (gameArgs) {
            startRuntime(gameArgs);
        }
    });

    function startRuntime(gameArgs) {
        const discs = languageDiscs.map((data, index) => ({ name: index + '.iso', data }));
        for (const disc of discs) {
            gameArgs.push('--iso', '/discs/' + disc.name);
        }
        self.Module = {
            arguments: [...gameArgs, ...args],
            // (the pthreads' workers load the runtime itself, not this file)
            mainScriptUrlOrBlob: 'imoq.js',
            print: log,
            printErr: log,
            monitorRunDependencies: left => log(`[web] waiting on ${left} startup steps`),
            preRun: [() => {
                if (useGpu) {
                    addRunDependency('webgpu');
                    setupGpu().then(() => removeRunDependency('webgpu'));
                }
                log('[web] runtime loaded; mounting the files');
                FS.mkdir('/data');
                if (store.ready) {
                    FS.mkdir('/store');
                    const mounted = FS.mount(STOREFS, {}, '/store');
                    STOREFS.populate(mounted);
                }
                if (base || (isos && isos.length)) {
                    // (the player's base.zip, or their disc images: read a slice at a time, never copied)
                    FS.mount(WORKERFS, { files: base ? [base] : isos }, '/data');
                } else if (baseUrl) {
                    // From a server, by byte ranges (synchronous requests: workers only), a megabyte at a time
                    FS.createLazyFile('/data', 'base.zip', baseUrl, true, false);
                }
                if (discs.length) {
                    FS.mkdir('/discs');
                    FS.mount(WORKERFS, { blobs: discs }, '/discs');
                }
                mountMods();
                FS.mkdir('/save');
                FS.mount(IDBFS, {}, '/save');
                FS.chdir('/save'); // Keep memcard/, imoq.ini and languages/artwork.zip in IndexedDB.
                addRunDependency('saves');
                probeIndexedDB();
                let settled = false;
                // IndexedDB can leave a request unanswered (another copy of the page holding the
                // database, a browser setting): after a while, start without the kept saves
                const timer = setTimeout(() => {
                    if (!settled) {
                        settled = true;
                        log('[web] IndexedDB did not answer: starting without the kept saves (saves last until the page closes)');
                        try {
                            linkLoadOrder();
                            copyMemcard();
                        } finally {
                            removeRunDependency('saves');
                        }
                    }
                }, 8000);
                FS.syncfs(true, err => {
                    if (settled) {
                        log('[web] IndexedDB answered late' + (err ? ': ' + err : ''));
                        return;
                    }
                    settled = true;
                    clearTimeout(timer);
                    if (err) {
                        log('[web] could not read the kept saves: ' + err);
                    }
                    log('[web] kept saves read');
                    try {
                        linkLoadOrder();
                        copyMemcard();
                    } finally {
                        removeRunDependency('saves');
                    }
                });
            }],
            // (the game ending: exit() shows as an ExitStatus thrown on this thread, a crash as an abort)
            onExit: status => log(`[web] the game exited (status ${status}): see the lines above`),
            onAbort: what => log('[web] the game stopped: ' + what),
            onRuntimeInitialized: () => {
                log('[web] runtime ready; starting the game');
                const shared = _imoq_web_shared();
                sharedBase = shared >>> 2;
                if (pageSize && pageSize.w > 0 && pageSize.h > 0) {
                    canvas.width = pageSize.w;
                    canvas.height = pageSize.h;
                    _imoq_web_canvas_size(pageSize.w, pageSize.h, Math.round((pageSize.dpr || 1) * 1000));
                }
                if (gpu) {
                    mode = _imoq_web_gpu_init(gpu.bgra ? 1 : 0, gpu.unclippedDepth ? 1 : 0) ? 'webgpu' : null;
                }
                if (!mode) {
                    ctx2d = canvas.getContext('2d');
                    mode = ctx2d ? '2d' : 'none';
                    if (gpu) {
                        log('[web] the WebGPU renderer did not start: drawing software frames');
                    }
                }
                postMessage({ memory: wasmMemory.buffer, shared, renderer: mode });
                tick(0);
                setInterval(() => persist(null), 10000);
            },
        };
        // The mods folder the player chose (docs/web.md): read where it is, a slice at a time, at
        // /modsrc. The game's --mods is /mods, made here of links to its mods, so that what the game
        // writes there can be: .cache (zips of a folder's layout unpacked, in memory for this run)
        // and load_order.txt (Aura Settings' Mods page), a link to one kept with the saves.
        function mountMods() {
            if (!mods || !mods.length) {
                return;
            }
            FS.mkdir('/modsrc');
            FS.mount(WORKERFS, { blobs: mods.map(m => ({ name: m.path, data: m.file })) }, '/modsrc');
            // (WORKERFS dates blobs with the mount's time: the files' own, so that the packed
            //  members' cache keys, of names, sizes and times, last between starts)
            for (const m of mods) {
                try {
                    const node = FS.lookupPath('/modsrc/' + m.path).node;
                    if (m.file.lastModified) {
                        node.atime = node.mtime = node.ctime = m.file.lastModified;
                    }
                } catch (e) {
                    // (a name WORKERFS couldn't place: its date stays the mount's)
                }
            }
            // (the folders made again in memory, each file a link to the chosen one: what the game
            //  writes beside a mod's files, such as a glTF import's converted pictures, lands in
            //  memory for this run, and the folder on the player's disk is never written)
            const mirror = (from, to) => {
                FS.mkdir(to);
                for (const name of FS.readdir(from)) {
                    if (name === '.' || name === '..') {
                        continue;
                    }
                    const src = from + '/' + name;
                    if (FS.isDir(FS.stat(src).mode)) {
                        mirror(src, to + '/' + name);
                    } else {
                        FS.symlink(src, to + '/' + name);
                    }
                }
            };
            FS.mkdir('/mods');
            let n = 0;
            for (const name of FS.readdir('/modsrc')) {
                if (name === '.' || name === '..' || name === '.cache' || name.toLowerCase() === 'load_order.txt') {
                    continue;
                }
                const src = '/modsrc/' + name;
                if (FS.isDir(FS.stat(src).mode)) {
                    mirror(src, '/mods/' + name);
                } else {
                    FS.symlink(src, '/mods/' + name); // (a zip: read where it is)
                }
                n++;
            }
            FS.mkdir('/mods/.cache');
            log(`[web] mods folder: ${n} mods (${mods.length} files)`);
        }
        function linkLoadOrder() {
            if (!mods || !mods.length) {
                return;
            }
            const kept = '/save/mods_load_order.txt';
            try {
                if (!FS.analyzePath(kept).exists) {
                    // (the folder's own order to begin with; none: every mod, by name)
                    const own = FS.analyzePath('/modsrc/load_order.txt').exists ? FS.readFile('/modsrc/load_order.txt') : new Uint8Array(0);
                    FS.writeFile(kept, own);
                }
                FS.symlink(kept, '/mods/load_order.txt');
            } catch (e) {
                log('[web] could not keep the mods\' order: ' + describe(e));
            }
        }
        // A memory card folder the player chose: copied over what's kept
        function copyMemcard() {
            if (!memcard || !memcard.length) {
                return;
            }
            clearStrayCardFiles();
            // (one that can't be written is skipped: before, its error escaped and the start hung)
            const reader = new FileReaderSync();
            let copied = 0;
            for (const f of memcard) {
                try {
                    if (f.keys) {
                        mergeKeys(new TextDecoder().decode(reader.readAsArrayBuffer(f.file)));
                        copied++;
                        continue;
                    }
                    writeSave('memcard/' + f.path, new Uint8Array(reader.readAsArrayBuffer(f.file)));
                    copied++;
                } catch (e) {
                    log(`[web] could not copy memory card file ${f.path}: ${describe(e)}`);
                }
            }
            log(`[web] copied ${copied} of ${memcard.length} memory card files`);
        }
        // server-keys.txt from a saves zip: its keys come first (the game reads a server's first
        // line), the ones kept here stay below them, so none is lost.
        function mergeKeys(text) {
            const lines = t => t.split(/\r?\n/).filter(l => /^[0-9a-f]{32} [0-9a-f]{32}$/i.test(l));
            const incoming = lines(text);
            let kept = [];
            try {
                kept = lines(FS.readFile('/save/server-keys.txt', { encoding: 'utf8' }));
            } catch (e) {
                // (none yet)
            }
            const all = [...new Set([...incoming, ...kept])];
            FS.writeFile('/save/server-keys.txt', all.length ? all.join('\n') + '\n' : '');
            const ids = new Set(incoming.map(l => l.slice(0, 32)));
            log(`[web] keys to characters on ${ids.size} server${ids.size === 1 ? '' : 's'} added from the saves`);
        }
        // A card's root holds only save folders. Files there came from a save folder chosen before the
        // page told the two kinds of choice apart (its files landed at the root): removed.
        function clearStrayCardFiles() {
            let names = [];
            try {
                names = FS.readdir('/save/memcard');
            } catch (e) {
                return;
            }
            for (const name of names) {
                const path = '/save/memcard/' + name;
                try {
                    if (name !== '.' && name !== '..' && FS.isFile(FS.stat(path).mode)) {
                        FS.unlink(path);
                        log('[web] removed a stray file at the memory card\'s root: ' + name);
                    }
                } catch (e) {
                    log(`[web] could not remove ${path}: ${describe(e)}`);
                }
            }
        }
        log(`[web] loading the runtime (${memcard ? memcard.length : 0} memory card files to copy)`);
        importScripts('imoq.js');
    }
};

// The game's --base (and --iso) from what the page sent: the player's base.zip, the test server's,
// the four disc images to build it from into the browser's storage, or the one built there before.
async function chooseGameData(base, baseUrl, isos) {
    const haveStore = await openStore();
    const stored = haveStore && store.files['/base.zip'] !== undefined;
    if (base) {
        return ['--base', '/data/' + base.name];
    }
    if (baseUrl) {
        return ['--base', '/data/base.zip'];
    }
    if (isos && isos.length) {
        if (!haveStore) {
            fatal('The game data can\'t be built here: this browser\'s storage is unavailable (see the log).');
            return null;
        }
        // (6.5 GB, plus its temporary copy's last 0.8 GB of voices while it's written)
        const need = 7.6e9 - (stored ? store.slots[store.files['/base.zip']].getSize() : 0);
        try {
            const est = await navigator.storage.estimate();
            const free = est.quota - est.usage;
            if (free < need) {
                fatal(`Building the game data needs about ${(need / 1e9).toFixed(1)} GB of this browser's storage, and it offers ${(free / 1e9).toFixed(1)} GB here. Free some disk space, or choose base.zip instead.`);
                return null;
            }
        } catch (e) {
            log('[web] could not ask how much storage there is: ' + describe(e));
        }
        log(`[web] building the game data from ${isos.length} disc images into this browser's storage (the first start only; a few minutes)`);
        return ['--base', '/store/base.zip', ...isos.flatMap(f => ['--iso', '/data/' + f.name])];
    }
    if (stored) {
        log('[web] the game data kept in this browser');
        return ['--base', '/store/base.zip'];
    }
    fatal('No game data: choose base.zip, or the four disc images to build it from.');
    return null;
}

function fatal(text) {
    log('[web] ' + text);
    postMessage({ fatal: text });
}

// An error as text: Emscripten throws plain objects (an FS error with its errno, an exit's status).
function describe(e) {
    if (!e || typeof e !== 'object') {
        return String(e);
    }
    if (e.stack) {
        return e.stack;
    }
    const parts = [e.name, e.message, e.errno !== undefined ? 'errno ' + e.errno : null, e.status !== undefined ? 'status ' + e.status : null];
    return parts.filter(x => x !== null && x !== undefined).join(', ') || JSON.stringify(e);
}
self.addEventListener('error', e => log('[web] error: ' + (e.error ? describe(e.error) : e.message)));
self.addEventListener('unhandledrejection', e => log('[web] error: ' + describe(e.reason)));
