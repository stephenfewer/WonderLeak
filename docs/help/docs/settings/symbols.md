title:      Settings - Symbols
desc:       WonderLeak Help
date:       2026/12/16
version:    1.5.0
template:   document
nav:        Application __4__ >Settings __10__>Symbols __3__

![](settings3.png ""){: .noborder}

* **External module paths** - A semicolon (`;`) separated list containing either directory paths or file names. If a call stack entry belongs to a module that matches a file name from this list or a module that is located in a directory path from this list, then that call stack entry will be from an external module.

* **Tag as ignore, allocations with call stacks that contain these functions** - Enter function names separated by semicolons. Use either `oleaut32.dll!InitAppData` or `InitAppData`. WonderLeak tags allocations whose call stacks contain a matching function. Use the mangled name when available and omit any offset.

* **Display source files** - Enable to allow the displaying of a source code file in the user interface when a user selects an entry in the call stack.

* **Query source files** - Enable to allow WonderLeak read source code files and test for the presence of an ignore line comment tag.

* **Source file local search paths** - Some symbols (Such as TD32) may only provide relative source file paths as opposed to absolute file paths. If this happens you will need to manually specify one or more directory paths to allow WonderLeak resolve a relative source file path to an absolute source file path, allowing the source file to be read from disk and displayed in the user interface. The search paths are semicolon (`;`) separated.

* **Use _NT_SYMBOL_PATH** - When resolving symbols in the PDB format the `_NT_SYMBOL_PATH` environment variable can be queried to instruct symbol resolution of the location of the remote symbol servers and local symbol file caches to use. Disable this option if you want to manually specify a custom symbol search path for PDB symbols.

* **Custom symbol path** - If 'Use _NT_SYMBOL_PATH' is disabled you may manually specify a PDB symbol search path to use.

* **Use source server for trusted PDBs (can execute commands)** - Disabled by default. Source-indexed PDBs can contain commands which Microsoft DbgHelp executes while retrieving source. Enable this option only when every PDB and its source-server configuration comes from a publisher you trust. A malicious or tampered PDB can run arbitrary commands with the permissions of WonderLeak.

* **Source server cache path** - The location to store source code downloaded after source-server support is explicitly enabled.
