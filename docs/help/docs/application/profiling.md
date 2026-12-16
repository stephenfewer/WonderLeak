title:      Application - Profiling
desc:       WonderLeak Help
date:       2022/09/19
version:    1.5.0
template:   document
nav:        Application __4__>Profiling __2__

While a new session is being created a Profiling window will be displayed to show the current state of the session. While the target application is running you will see a plot displaying the total count and size of all current allocations in the process.

![](profiling1.png ""){: .noborder}

* **Finish Profiling** - Stop profiling, terminate the target process and create the session.
* **Take Snapshot** - Take a new snapshot of all current allocations in the process and continue profiling.
* **Cancel Profiling** - Terminate the target process and do not create a new session.

If you close WonderLeak while profiling is in progress, it asks you to finish or cancel profiling first. When closing a completed session, you can cancel the save prompt to keep the session open. The session also stays open if saving fails.

After the target application has terminated, WonderLeak will build the session (Unless Cancel Profiling was chosen). Building the session requires loading symbol information. The progress of this will now be displayed. As some symbols may need to be fetched from a remote symbol server, this may take an additional amount of time while the symbols files are being downloaded, however these symbol files are cached and will only be downloaded it they are not found in the cache.

Source-server retrieval is disabled by default because source-indexed PDBs can contain commands which DbgHelp executes. If you explicitly enable source-server support, use it only with trusted PDBs and source-server configurations. Retrieved source files are cached in the configured source-server cache.

![](profiling2.png ""){: .noborder}

Once all required symbols have been loaded the new session will be displayed in the UI.
