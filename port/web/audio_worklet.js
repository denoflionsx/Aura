// The game's sound in the browser (docs/web.md): an AudioWorklet that plays the ring the web host
// (port/host/host_web.cpp, AudioRing) mixes into ahead of it, in the wasm memory both share.
'use strict';

class ImoqAudio extends AudioWorkletProcessor {
    constructor() {
        super();
        this.head = null;
        this.underruns = 0;
        this.stopped = false;
        this.port.onmessage = e => {
            if (e.data.stop) {
                this.stopped = true; // (its runtime ended, a restart: the node goes away)
                return;
            }
            const { memory, ring } = e.data;
            // write, read, capacity, playing; then the samples
            this.head = new Uint32Array(memory, ring, 4);
            const capacity = this.head[2];
            this.mask = capacity - 1;
            this.samples = new Float32Array(memory, ring + 16, capacity * 2);
        };
    }

    process(inputs, outputs) {
        const out = outputs[0];
        const left = out[0], right = out[1] || out[0];
        if (this.stopped) {
            return false;
        }
        if (!this.head) {
            return true;
        }
        const r = Atomics.load(this.head, 1);
        const queued = (Atomics.load(this.head, 0) - r) >>> 0;
        const n = Math.min(left.length, queued);
        const s = this.samples, mask = this.mask;
        for (let i = 0; i < n; i++) {
            const j = ((r + i) & mask) * 2;
            left[i] = s[j];
            right[i] = s[j + 1];
        }
        if (n < left.length) {
            left.fill(0, n);
            right.fill(0, n);
            // (counted only while the host plays: word 3 set, and something mixed once)
            if (Atomics.load(this.head, 3) && Atomics.load(this.head, 0) && this.underruns++ % 200 === 0 && this.underruns > 1) {
                this.port.postMessage({ underruns: this.underruns });
            }
        }
        Atomics.store(this.head, 1, (r + n) >>> 0);
        return true;
    }
}

registerProcessor('imoq-audio', ImoqAudio);
