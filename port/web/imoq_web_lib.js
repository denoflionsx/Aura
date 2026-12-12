// The web build's JavaScript library (linked with --js-library: docs/web.md).
addToLibrary({
    // The canvas boot.js was given (an OffscreenCanvas: Module.imoqCanvas), under the name the
    // WebGPU renderer asks webgpu.h for (wgpu_renderer.cpp): a worker has no document to look in.
    imoq_web_register_canvas__deps: ['$specialHTMLTargets'],
    imoq_web_register_canvas: () => {
        specialHTMLTargets['#imoq'] = Module['imoqCanvas'];
        return Module['imoqCanvas'] ? 1 : 0;
    },
});
