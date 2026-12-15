> [!WARNING]
> **Pre-built Installed Builds are no longer distributed in this repository.**
>
> Versions are still tracked via [Tags](https://github.com/ryugibo/UnrealEngine-Angelscript/tags), but due to the updated Unreal Engine EULA requirements and this fork becoming public, maintaining and distributing binary Installed Builds is no longer feasible.
>
> If you need an Installed Build, please build it directly from source. Use of this source code is governed by the licenses and Unreal Engine EULA in `LICENSE.md` and `LICENSE.txt`.
>
> I still generate and use my own Installed Builds using the command below:
>
> ```bat
> "Engine\Build\BatchFiles\RunUAT.bat" ArchiveInstalledBuild -BuiltDirectory="C:\ueas\5.x.x" -archive="5.x.x-angelscript.7z" -7z="C:\Program Files\7-Zip\7z.exe"
> ```
>
> Detailed build options can be found [here](Engine/Source/Programs/AutomationTool/Scripts/ArchiveInstalledBuild.Automation.cs).

---

# Unreal Engine Angelscript
See the [http://angelscript.hazelight.se](http://angelscript.hazelight.se/) website for more documentation.

Join the [UnrealEngine-Angelscript Discord Server](https://discord.gg/39wmC2e) for any questions or comments.

## What is it?
UnrealEngine-Angelscript is a set of engine modifications and a plugin for UE5 that integrates a fully-featured scripting language.  
It is actively developed by [Hazelight](http://hazelight.se), creators of [Split Fiction](https://www.ea.com/games/split-fiction/split-fiction) and [It Takes Two](https://www.ea.com/games/it-takes-two), which were shipped with the majority of their gameplay written in angelscript.  
Games from [several other studios](http://angelscript.hazelight.se/project/resources) have also been released using UnrealEngine-Angelscript.

See [Scripting Introduction](http://angelscript.hazelight.se/getting-started/introduction/) for a guide on getting started with the scripting language.
