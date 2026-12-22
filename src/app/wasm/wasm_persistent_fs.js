(function installOurPaintBrowserShortcutGuard() {
    if (typeof document === 'undefined') {
        return;
    }

    // Capture save shortcuts before the browser handles them while letting Qt process the key.
    window.addEventListener('keydown', function(event) {
        if (!(event.ctrlKey || event.metaKey) || event.altKey || event.isComposing) {
            return;
        }

        const key = event.key.toLowerCase();
        if ((key === 'n' && !event.shiftKey) || key === 'o' || key === 's' || key === 'z' || key === 'y') {
            event.preventDefault();
        }
    }, {capture: true, passive: false});
})();

Module.preRun = Module.preRun || [];
Module.preRun.push(function() {
    const mountPoint = '/home/web_user';
    FS.mount(IDBFS, {autoPersist: true}, mountPoint);

    const dependency = 'ourpaint-idbfs-initial-sync';
    addRunDependency(dependency);
    FS.syncfs(true, function(error) {
        if (error) {
            console.error('OurPaint could not restore browser files.', error);
        }
        removeRunDependency(dependency);
    });
});
