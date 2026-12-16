// Copyright ryugibo. All Rights Reserved.

using System;
using System.IO;
using System.Threading;
using System.Linq;
using AutomationTool;
using EpicGames.Core;
using Microsoft.Extensions.Logging;
using UnrealBuildBase;


[Help("Archive InstalledBuild Win64 into 7z")]
[Help("7z=<7z.exe>", "(Optional) Path to 7z executable. If omitted, archive creation is skipped.")]
[Help("Archive=<PathTo7z>", "(Optional) Required when -7z is specified. Output .7z file path (absolute or relative to current directory).")]
[Help("BuiltDirectory=<Path>", "(Optional) Target directory for the installed build output (e.g. C:\\ueas\\5.x.x). Existing directory will be replaced after build succeeds.")]
[Help("SkipBuild", "(Optional) Do not build installed build. Make archive using exists build")]
public sealed class ArchiveInstalledBuild : BuildCommand
{
	public override void ExecuteBuild()
	{
		// 0. Parse arguments
		string Exe7z = ParseParamValue("7z", "");
		bool bArchive = !string.IsNullOrWhiteSpace(Exe7z);
		string ArchiveFilePath = "";
		if (bArchive)
		{
			if (!FileExists(Exe7z))
			{
				throw new AutomationException(
					"Missing 7z executable: {0}",
					Exe7z
				);
			}

			ArchiveFilePath = ParseParamValue("Archive", "");

			if (string.IsNullOrWhiteSpace(ArchiveFilePath) ||
				!string.Equals(
					System.IO.Path.GetExtension(ArchiveFilePath),
					".7z",
					StringComparison.OrdinalIgnoreCase
				))
			{
				throw new AutomationException(
					"Missing -Archive=... argument. No .7z archive file specified."
				);
			}
		}

		bool bBuild = !ParseParam("SkipBuild");

		string ParentBuiltDir = Path.Combine(CommandUtils.CmdEnv.LocalRoot, "LocalBuilds", "Engine");
		string WindowsOutputDir = Path.Combine(ParentBuiltDir, "Windows");
		string BuiltDir = ParseParamValue("BuiltDirectory", "");
		if (!string.IsNullOrWhiteSpace(BuiltDir))
		{
			BuiltDir = Path.GetFullPath(BuiltDir).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
			ParentBuiltDir = Path.GetDirectoryName(BuiltDir) ?? "";
			if (string.IsNullOrWhiteSpace(ParentBuiltDir))
			{
				throw new AutomationException("Invalid -BuiltDirectory=... argument: {0}", BuiltDir);
			}
			WindowsOutputDir = Path.Combine(ParentBuiltDir, "Windows");
		}
		else
		{
			BuiltDir = WindowsOutputDir;
		}

		// 1. Make Installed Build
		if (bBuild)
		{
			string CommandLineArgs = $$"""
			BuildGraph
			-script=Engine/Build/InstalledEngineBuild.xml
			-target="Make Installed Build Win64"
			-nosign
			-set:GameConfigurations=Development
			-set:WithWin64=true
			-set:WithDDC=false
			-set:WithAndroid=false
			-set:WithLinux=false
			-set:WithLinuxArm64=false
			-set:WithIOS=false
			-set:WithTVOS=false
			-set:WithMac=false
			-set:WithWasm=true
			-set:WithWasmWin64=true
			-set:BuiltDirectory="{{ParentBuiltDir}}"
			""".ReplaceLineEndings(" ");

			CommandUtils.RunUAT(CommandUtils.CmdEnv, CommandLineArgs, "ReleaseInstalledBuild");

			if (!string.Equals(WindowsOutputDir, BuiltDir, StringComparison.OrdinalIgnoreCase))
			{
				if (Directory.Exists(BuiltDir))
				{
					Logger.LogInformation("Removing existing directory '{BuiltDir}'", BuiltDir);
					Directory.Delete(BuiltDir, true);
				}

				Directory.Move(WindowsOutputDir, BuiltDir);
				Logger.LogInformation("Renamed '{WindowsOutputDir}' to '{BuiltDir}'", WindowsOutputDir, BuiltDir);
			}
		}

		// 2. Archive
		if (bArchive)
		{
			FileReference ArchiveFile = new FileReference(ArchiveFilePath);

			int SystemThreadCount = Environment.ProcessorCount;
			double CompressionThreadRatio = 0.70;
			int CompressionThreadCount = Math.Max(1, (int)(SystemThreadCount * CompressionThreadRatio));

			string Args7z = $$"""
			a
			"{{ArchiveFile.FullName}}"
			"*"
			-t7z
			-mx=9
			-ms=on
			-x!*.pdb
			-r
			-v2000m
			-mmt={{CompressionThreadCount}}
			-bsp1	
			""".ReplaceLineEndings(" ");

			IProcessResult Process7z = Run(Exe7z, Args7z, Options: ERunOptions.NoWaitForExit, WorkingDir: BuiltDir);

			using (LogStatusScope Scope = new LogStatusScope("Running 7z... "))
			{
				while (!Process7z.HasExited)
				{
					Thread.Sleep(100);
	
					Scope.SetProgress(GetLastLine(Process7z.Output));
				}
			}
			if (Process7z.ExitCode != 0)
			{
				throw new AutomationException("Failed run 7z. {0}{1}", Environment.NewLine, Process7z.Output);
			}
		}
	}

	public static string GetLastLine(string multiLineString)
	{
		if (string.IsNullOrEmpty(multiLineString))
		{
			return string.Empty;
		}

		// 1. 문자열 전체의 앞뒤에서 공백 및 개행 문자(\r, \n 등)를 제거합니다. (최적화)
		string trimmedString = multiLineString.Trim();

		if (string.IsNullOrEmpty(trimmedString))
		{
			return string.Empty;
		}

		int currentPosition = trimmedString.Length;

		while (currentPosition > 0)
		{
			// 2. 현재 위치에서 가장 가까운 개행 문자(\n 또는 \r)를 역방향으로 찾습니다.
			int lineFeedIndex = trimmedString.LastIndexOf('\n', currentPosition - 1);
			int carriageReturnIndex = trimmedString.LastIndexOf('\r', currentPosition - 1);

			// 가장 뒤에 있는 개행 문자의 인덱스를 찾습니다.
			int lastLineBreakIndex = Math.Max(lineFeedIndex, carriageReturnIndex);

			// 3. 현재 행의 시작과 끝을 결정하고 추출합니다.
			int startIndex = (lastLineBreakIndex == -1) ? 0 : (lastLineBreakIndex + 1);
			int length = currentPosition - startIndex;

			string line = trimmedString.Substring(startIndex, length);

			// 4. 행의 유효성을 최종 검사합니다.
			if (!string.IsNullOrWhiteSpace(line))
			{
				// 유효한 내용을 가진 첫 번째 행을 찾았으므로 반환합니다.
				return line;
			}

			// 5. 다음 검색을 위해 currentPosition을 업데이트합니다.
			if (lastLineBreakIndex == -1)
			{
				// 개행 문자를 더 이상 찾지 못했다면 루프를 종료합니다.
				break;
			}

			// 개행 문자 자체를 건너뛰기 위해 currentPosition을 업데이트합니다.
			currentPosition = lastLineBreakIndex;
		}

		return string.Empty;
	}
}
