using UnrealBuildTool;
using System;
using System.IO;

public class UERealtimeStreaming : ModuleRules
{
    public UERealtimeStreaming(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp14;

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "RenderCore", "RHI", "DeveloperSettings"
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "Projects"
        });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }

        bool bSupportedPlatform = Target.Platform == UnrealTargetPlatform.Win64;
        PublicDefinitions.Add("WITH_UE_REALTIME_STREAMING=" + (bSupportedPlatform ? "1" : "0"));

        if (bSupportedPlatform)
        {
            // UE4.27's bundled DX11 third-party package exposes the legacy DirectX
            // SDK d3d11.h, which predates the D3D11 video processor interfaces used
            // by this plugin. Link the system libraries directly so <d3d11.h> is
            // resolved from the target Windows SDK instead.
            PublicSystemLibraries.AddRange(new string[] { "dxgi.lib", "d3d11.lib" });

            string PluginRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", ".."));
            string ZlmConfig = Path.Combine(PluginRoot, "Config", "ZLMediaKit.ini");
            if (File.Exists(ZlmConfig))
            {
                RuntimeDependencies.Add("$(TargetOutputDir)/UERealtimeStreaming_ZLMediaKit.ini", ZlmConfig);
            }
            string NvencInclude = Path.Combine(PluginRoot, "ThirdParty", "NVENC", "Include");
            bool bHasNvencHeaders = File.Exists(Path.Combine(NvencInclude, "nvEncodeAPI.h"));
            PublicDefinitions.Add("WITH_NVIDIA_NVENC=" + (bHasNvencHeaders ? "1" : "0"));
            if (bHasNvencHeaders)
            {
                PrivateIncludePaths.Add(NvencInclude);
            }

            // ZLMediaKit is loaded dynamically. This avoids binding the UE module to a
            // particular mk_api import library and makes version mismatches diagnosable.
            string ZlmBin = Path.Combine(PluginRoot, "ThirdParty", "ZLMediaKit", "Bin", "Win64");
            string ZlmDll = Path.Combine(ZlmBin, "mk_api.dll");
            bool bHasZlmDll = File.Exists(ZlmDll);
            PublicDefinitions.Add("WITH_ZLMEDIAKIT=" + (bHasZlmDll ? "1" : "0"));
            if (bHasZlmDll)
            {
                RuntimeDependencies.Add("$(TargetOutputDir)/mk_api.dll", ZlmDll);

                foreach (string Dll in Directory.GetFiles(ZlmBin, "*.dll"))
                {
                    if (!Path.GetFileName(Dll).Equals("mk_api.dll", StringComparison.OrdinalIgnoreCase))
                    {
                        RuntimeDependencies.Add("$(TargetOutputDir)/" + Path.GetFileName(Dll), Dll);
                    }
                }
            }
        }
        else
        {
            PublicDefinitions.Add("WITH_NVIDIA_NVENC=0");
            PublicDefinitions.Add("WITH_ZLMEDIAKIT=0");
        }
    }
}
