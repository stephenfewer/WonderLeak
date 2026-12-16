title:      Integration - External IDE Tool
desc:       WonderLeak Help
date:       2022/09/19
version:    1.5.0
template:   document
nav:        Integration __5__>External IDE Tool __3__

You can add WonderLeak to your IDE as an external tool, allowing you to quickly open the WonderLeak GUI and pre populate the target of a new profiling session.

The WonderLeak GUI accepts the following command line arguments to pre populate a new session:

```bash
 -D, --current-dir <dirpath>                                Set the target processes current working directory to <dirpath> (Optional).
 -E, --environment <value>                                  Pass the <value> to the target processes environment block (Optional).
     -- <targetfile> [<arg> ...]                            The <targetfile> to profile. Anything after <targetfile> will be passed as arguments to the target process (Required).
```

In both examples replace `<install directory>` with your actual installation
or portable directory.

#### Microsoft Visual Studio

To add a new external tool within Visual Studio, from the main menu, navigate to **Tools** -> **External Tools...** -> **Add** and enter the following parameters for a new external tool.

* Title: `&WonderLeak - New Session`
* Command: `<install directory>\WonderLeakGUI.exe`
* Arguments: `-D $(TargetDir) -- $(TargetPath)`

![](visualstudio_tool1.png "")

#### Embarcadero RAD Studio (Delphi and C++ Builder)

To add a new external tool within RAD Studio, from the main menu, navigate to **Tools** -> **Configure Tools...** -> **Add** and enter the following parameters for a new external tool.

* Title: `WonderLeak - New Session`
* Program: `<install directory>\WonderLeakGUI.exe`
* Parameters: `-- $EXENAME`

![](radstudio_tool1.png "")
