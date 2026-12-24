#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BasaltImport.generated.h"

// v3: turns the raw rock written by Tools/basalt_assets.py into assets in Content/OceanicV3.
//   UnrealEditor-Cmd OceanicMemory.uproject -run=BasaltImport [-Only=textures,meshes,materials]
UCLASS()
class UBasaltImportCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
