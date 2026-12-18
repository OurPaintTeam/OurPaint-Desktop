(function installOurPaintBrowserShortcutGuard() {
    if (typeof document === 'undefined') {
        return;
    }

    // Let Qt receive application shortcuts while suppressing browser actions
    // such as Save Page and Open File when the browser exposes cancellable events.
    document.addEventListener('keydown', function(event) {
        if (!(event.ctrlKey || event.metaKey) || event.altKey || event.isComposing) {
            return;
        }

        const key = event.key.toLowerCase();
        if ((key === 'n' || key === 'o' || key === 's' || key === 'z' || key === 'y') &&
            event.cancelable) {
            event.preventDefault();
        }
    }, true);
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
