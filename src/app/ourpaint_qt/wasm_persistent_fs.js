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