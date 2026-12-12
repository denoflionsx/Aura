// Memory card ZIPs. Write stored entries and read stored or deflated entries.
'use strict';

const ZIP_CRC_TABLE = (() => {
    const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
        let c = n;
        for (let k = 0; k < 8; k++) {
            c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
        }
        t[n] = c >>> 0;
    }
    return t;
})();

function zipCrc32(bytes) {
    let c = 0xFFFFFFFF;
    for (let i = 0; i < bytes.length; i++) {
        c = ZIP_CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
    }
    return (c ^ 0xFFFFFFFF) >>> 0;
}

// The DOS time and date of a JS time (zip's own format)
function zipDosTime(ms) {
    const d = new Date(ms || Date.now());
    const time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1);
    const date = (Math.max(0, d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate();
    return { time, date };
}

// entries: [{ path, data: Uint8Array, time }] (path with '/' separators) -> Blob
function zipWrite(entries) {
    const enc = new TextEncoder();
    const parts = [];
    const central = [];
    let offset = 0;
    for (const e of entries) {
        const name = enc.encode(e.path);
        const crc = zipCrc32(e.data);
        const { time, date } = zipDosTime(e.time);
        const local = new DataView(new ArrayBuffer(30));
        local.setUint32(0, 0x04034B50, true);
        local.setUint16(4, 20, true);       // version needed
        local.setUint16(6, 0x0800, true);   // UTF-8 names
        local.setUint16(8, 0, true);        // stored
        local.setUint16(10, time, true);
        local.setUint16(12, date, true);
        local.setUint32(14, crc, true);
        local.setUint32(18, e.data.length, true);
        local.setUint32(22, e.data.length, true);
        local.setUint16(26, name.length, true);
        local.setUint16(28, 0, true);
        parts.push(local.buffer, name, e.data);
        const cd = new DataView(new ArrayBuffer(46));
        cd.setUint32(0, 0x02014B50, true);
        cd.setUint16(4, 20, true);
        cd.setUint16(6, 20, true);
        cd.setUint16(8, 0x0800, true);
        cd.setUint16(10, 0, true);
        cd.setUint16(12, time, true);
        cd.setUint16(14, date, true);
        cd.setUint32(16, crc, true);
        cd.setUint32(20, e.data.length, true);
        cd.setUint32(24, e.data.length, true);
        cd.setUint16(28, name.length, true);
        cd.setUint32(42, offset, true);
        central.push(cd.buffer, name);
        offset += 30 + name.length + e.data.length;
    }
    let cdSize = 0;
    for (const c of central) {
        cdSize += c.byteLength;
    }
    const end = new DataView(new ArrayBuffer(22));
    end.setUint32(0, 0x06054B50, true);
    end.setUint16(8, entries.length, true);
    end.setUint16(10, entries.length, true);
    end.setUint32(12, cdSize, true);
    end.setUint32(16, offset, true);
    return new Blob([...parts, ...central, end.buffer], { type: 'application/zip' });
}

// A zip (Blob) -> [{ path, data: Uint8Array }], its files only (folders are implied by the paths)
async function zipRead(blob) {
    const buf = new Uint8Array(await blob.arrayBuffer());
    const view = new DataView(buf.buffer);
    let end = -1;
    for (let i = buf.length - 22; i >= Math.max(0, buf.length - 65557); i--) {
        if (view.getUint32(i, true) === 0x06054B50 && i + 22 + view.getUint16(i + 20, true) === buf.length) {
            end = i;
            break;
        }
    }
    if (end < 0) {
        throw new Error('not a zip file');
    }
    const count = view.getUint16(end + 10, true);
    let p = view.getUint32(end + 16, true);
    const directory = p;
    if (directory + view.getUint32(end + 12, true) > end || view.getUint16(end + 8, true) !== count) {
        throw new Error('Invalid ZIP directory');
    }
    const dec = new TextDecoder();
    const out = [];
    for (let n = 0; n < count; n++) {
        if (p + 46 > end || view.getUint32(p, true) !== 0x02014B50) {
            throw new Error('a damaged zip file');
        }
        const method = view.getUint16(p + 10, true);
        const crc = view.getUint32(p + 16, true);
        const length = view.getUint32(p + 24, true);
        const size = view.getUint32(p + 20, true);
        const nameLen = view.getUint16(p + 28, true);
        const extraLen = view.getUint16(p + 30, true);
        const commentLen = view.getUint16(p + 32, true);
        const localAt = view.getUint32(p + 42, true);
        const path = dec.decode(buf.subarray(p + 46, p + 46 + nameLen)).replace(/\\/g, '/');
        p += 46 + nameLen + extraLen + commentLen;
        if (p > end || localAt + 30 > directory || view.getUint32(localAt, true) !== 0x04034B50) {
            throw new Error('Invalid ZIP entry');
        }
        if (!path || path.startsWith('/') || path.includes('\0') || path.split('/').includes('..')) {
            throw new Error('Invalid save path');
        }
        if (path.endsWith('/')) {
            continue;
        }
        const dataAt = localAt + 30 + view.getUint16(localAt + 26, true) + view.getUint16(localAt + 28, true);
        if (dataAt + size > directory) {
            throw new Error('Truncated ZIP entry');
        }
        const raw = buf.subarray(dataAt, dataAt + size);
        let data;
        if (method === 0) {
            data = raw.slice();
        } else if (method === 8) {
            const stream = new Blob([raw]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
            data = new Uint8Array(await new Response(stream).arrayBuffer());
        } else {
            throw new Error(`${path}: compressed in a way this page can't read (method ${method})`);
        }
        if (data.length !== length || zipCrc32(data) !== crc) {
            throw new Error('Damaged save file: ' + path);
        }
        out.push({ path, data });
    }
    return out;
}
