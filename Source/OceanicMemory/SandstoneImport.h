#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SandstoneImport.generated.h"

// v3: turns the raw rock written by Tools/sandstone_assets.py into assets in Content/OceanicV3.
//   UnrealEditor-Cmd OceanicMemory.uproject -run=SandstoneImport [-Only=textures,meshes,materials]
UCLASS()
class USandstoneImportCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
