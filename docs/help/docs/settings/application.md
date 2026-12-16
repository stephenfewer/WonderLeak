title:      Settings - Application
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Application __4__ >Settings __10__>Application __1__

![](settings1.png ""){: .noborder}

The startup and source reload options apply only to the standalone application.
{: .info}

* **Start application maximized** - Enable to create the main window in a maximized state upon application startup.

* **Show 'New Session' window upon startup** - Enable to display the 'New Session' window upon application startup.

* **Confirm before reloading modified source files** - Enable to display a confirmation dialog asking the user if they wish to reload a [source file](../application/source_files.md) which is currently being displayed in the application but has been modified by something outside of the application. Disable to never reload an externally modified source file.

* **External Editor** - An external editor may be used to open source files that are displayed by WonderLeak. You may specify the path to your preferred external editor along with the command line to use to allow the external editor open the desired file and line number. You may use the tag `%WONDERLEAK_SOURCE_PATH%` in place of the currently selected source file path. You may use the tag `%WONDERLEAK_SOURCE_LINE%` in place of the currently selected source file line number.
