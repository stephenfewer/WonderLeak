title:      Application - Memory
desc:       WonderLeak Help
date:       2022/09/19
version:    1.5.0
template:   document
nav:        Application __4__>Memory __8__

You can [configure](new_session.md#options) a new profiling session to capture the bytes of an allocated chunk of memory (up to a maximum amount of 256 bytes). This option is enabled by default. When you select an allocation in a [Snapshot](snapshot.md#allocations) the contents of this allocation will be displayed in the Memory window.

The address of the allocated chunk is displayed in the left hand side column, the raw bytes in hex format are displayed in the center and the ASCII characters corresponding to these bytes (where applicable) are displayed to the right.

![](memory1.png ""){: .noborder}