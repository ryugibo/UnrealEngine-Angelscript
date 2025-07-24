using System.IO;
using AutomationTool;
using EpicGames.Core;
using UnrealBuildBase;
using Microsoft.Extensions.Logging;
using Microsoft.VisualStudio.Shell.Interop;


[Help("Dump angelscript documantation.")]
[Help("NaturalDocs=<NaturalDocs.exe>", "Path of NaturalDocs.exe")]
[Help("NaturalDocsParams=<...>", "Params for Run Natural Docs. except -i")]
[Help("Project=<Project.uproject>", "Project file name to be host.")]
public sealed class AngelscriptDumpDocs : BuildCommand
{
	public override void ExecuteBuild()
	{
		string NaturalDocsExePath = ParseParamValue("NaturalDocs");
		if(NaturalDocsExePath == null)
		{
			throw new AutomationException("Missing -NaturalDocs=... argument");
		}
		string NaturalDocsParams = ParseParamValue("NaturalDocsParams");
		if(NaturalDocsParams == null)
		{
			throw new AutomationException("Missing -NaturalDocsParams=... argument");
		}
		FileReference ProjectFile = ParseProjectParam();

		// Dump documents
		var EditorExe = HostPlatform.Current.GetUnrealExePath("UnrealEditor-Cmd.exe");
		RunCommandlet(ProjectFile, EditorExe, "AngelscriptDumpDocsCommandlet");

		// Run Natural Docs
		string ProjectDir = Path.GetDirectoryName(ProjectFile.FullName);

		string NaturalDocInputDirectory = Path.Combine(ProjectDir, "Docs", "angelscript", "generated");

		string NaturalDocsArgs = NaturalDocsParams;
		NaturalDocsArgs += " -i " + NaturalDocInputDirectory;
		if (Run(NaturalDocsExePath, NaturalDocsArgs).ExitCode != 0)
		{
			throw new AutomationException("Failed Natural Docs.");
		}
	}
}
