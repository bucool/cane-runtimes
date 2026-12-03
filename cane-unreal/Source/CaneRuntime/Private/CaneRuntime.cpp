#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "ShaderCore.h"
#include "Misc/Paths.h"

class FCaneRuntimeModule : public IModuleInterface
{
    virtual void StartupModule() override
    {
        AddShaderSourceDirectoryMapping(TEXT("/Plugin/Cane"), IPluginManager::Get().FindPlugin(TEXT("Cane"))->GetBaseDir() / TEXT("Shaders"));
    }
};
IMPLEMENT_MODULE(FCaneRuntimeModule, CaneRuntime)
