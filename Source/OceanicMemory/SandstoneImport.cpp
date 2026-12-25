#include "SandstoneImport.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialParameterCollection.h"
#include "MaterialShared.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/SavePackage.h"

namespace
{
const TCHAR* Root = TEXT("/Game/OceanicV3/");
FString Raw() { return FPaths::ProjectIntermediateDir() / TEXT("OceanicV3"); }

template <class T> T* Fresh(const FString& Name)
{
	UPackage* Package = CreatePackage(*(Root + Name));
	Package->FullyLoad();
	// An asset that already exists is emptied and filled again in place, so whatever points at it stays valid.
	T* Asset = NewObject<T>(Package, *Name, RF_Public | RF_Standalone);
	FAssetRegistryModule::AssetCreated(Asset);
	return Asset;
}

template <class T> T* Existing(const FString& Name) { return LoadObject<T>(nullptr, *(Root + Name + TEXT(".") + Name)); }

bool Keep(UObject* Asset)
{
	UPackage* Package = Asset->GetPackage();
	Package->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	UE_LOG(LogTemp, Display, TEXT("Sandstone: %s %s"), bSaved ? TEXT("saved") : TEXT("COULD NOT SAVE"), *Package->GetName());
	return bSaved;
}

bool Texture(const FString& Name, TextureCompressionSettings Compression, TextureAddress Address, bool bMips = true)
{
	FImage Image;
	if (!FImageUtils::LoadImage(*(Raw() / Name + TEXT(".png")), Image)) { UE_LOG(LogTemp, Error, TEXT("Sandstone: no picture %s"), *Name); return false; }
	Image.ChangeFormat(ERawImageFormat::RGBA16, EGammaSpace::Linear);
	UTexture2D* T = Fresh<UTexture2D>(Name);
	T->PreEditChange(nullptr);
	T->Source.Init(Image.SizeX, Image.SizeY, 1, 1, TSF_RGBA16, Image.RawData.GetData());
	T->SRGB = false; T->CompressionSettings = Compression; T->NeverStream = true; T->Filter = bMips ? TF_Trilinear : TF_Bilinear;
	T->MipGenSettings = bMips ? TMGS_SimpleAverage : TMGS_NoMipmaps;
	T->AddressX = Address; T->AddressY = Address; T->LODGroup = TEXTUREGROUP_Pixels2D;
	T->LODGroup = TEXTUREGROUP_World; T->MaxTextureSize = 0;
	T->PostEditChange();
	return Keep(T);
}

// The inside of the body: distance to the crust, when each front arrives, and how it breaks.
bool Volume()
{
	TArray64<uint8> Bytes;
	constexpr int32 X = 232, Y = 300, Z = 350;
	if (!FFileHelper::LoadFileToArray(Bytes, *(Raw() / TEXT("Body.vol"))) || Bytes.Num() != int64(X) * Y * Z * 8) { UE_LOG(LogTemp, Error, TEXT("Sandstone: no volume")); return false; }
	UVolumeTexture* T = Fresh<UVolumeTexture>(TEXT("T_Body"));
	T->PreEditChange(nullptr);
	T->Source.Init(X, Y, Z, 1, TSF_RGBA16F, Bytes.GetData());
	T->SRGB = false; T->CompressionSettings = TC_HDR; T->NeverStream = true; T->Filter = TF_Bilinear; T->MipGenSettings = TMGS_NoMipmaps;
	T->PowerOfTwoMode = ETexturePowerOfTwoSetting::None; T->AddressMode = TA_Clamp;
	T->PostEditChange();
	return Keep(T);
}

bool Mesh(const FString& Name, bool bNanite = true)
{
	TArray64<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *(Raw() / Name + TEXT(".mesh")))) { UE_LOG(LogTemp, Error, TEXT("Sandstone: no mesh %s"), *Name); return false; }
	const uint8* At = Bytes.GetData();
	const int32 NV = reinterpret_cast<const int32*>(At)[0], NF = reinterpret_cast<const int32*>(At)[1];
	At += 8;
	const FVector3f* P = reinterpret_cast<const FVector3f*>(At); At += int64(NV) * 12;
	const FVector3f* N = reinterpret_cast<const FVector3f*>(At); At += int64(NV) * 12;
	const FVector2f* UV = reinterpret_cast<const FVector2f*>(At); At += int64(NV) * 8;
	const uint8* C = At; At += int64(NV) * 4;
	const uint32* I = reinterpret_cast<const uint32*>(At);

	UStaticMesh* S = Fresh<UStaticMesh>(Name);
	S->GetStaticMaterials().Reset();
	S->GetStaticMaterials().Add(FStaticMaterial(Existing<UMaterialInterface>(bNanite ? TEXT("M_MonolithSandstone") : TEXT("M_ReliefSandOcean")), TEXT("Sand"), TEXT("Sand")));
	FMeshDescription D;
	FStaticMeshAttributes A(D);
	A.Register();
	D.ReserveNewVertices(NV); D.ReserveNewVertexInstances(NV); D.ReserveNewTriangles(NF); D.ReserveNewPolygons(NF);
	const FPolygonGroupID Group = D.CreatePolygonGroup();
	A.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Sand");
	auto Positions = A.GetVertexPositions(); auto Normals = A.GetVertexInstanceNormals(); auto Colors = A.GetVertexInstanceColors(); auto UVs = A.GetVertexInstanceUVs();
	for (int32 V = 0; V < NV; ++V)
	{
		const FVertexID Vertex = D.CreateVertex();
		Positions[Vertex] = P[V];
		const FVertexInstanceID Corner = D.CreateVertexInstance(Vertex);
		Normals[Corner] = N[V]; UVs.Set(Corner, 0, UV[V]);
		// Written as linear values. The build stores them as 8-bit color, which the material reads back as written.
		Colors[Corner] = FVector4f(FLinearColor(FColor(C[V * 4], C[V * 4 + 1], C[V * 4 + 2], C[V * 4 + 3])));
	}
	for (int32 T = 0; T < NF; ++T)
	{
		const FVertexInstanceID Corners[3] = { FVertexInstanceID(I[T * 3]), FVertexInstanceID(I[T * 3 + 1]), FVertexInstanceID(I[T * 3 + 2]) };
		D.CreateTriangle(Group, Corners);
	}
	S->SetNumSourceModels(1);
	FStaticMeshSourceModel& Model = S->GetSourceModel(0);
	Model.BuildSettings.bRecomputeNormals = false; Model.BuildSettings.bRecomputeTangents = false; Model.BuildSettings.bUseMikkTSpace = false;
	Model.BuildSettings.bGenerateLightmapUVs = false; Model.BuildSettings.bUseFullPrecisionUVs = true; Model.BuildSettings.bUseHighPrecisionTangentBasis = true; Model.BuildSettings.bRemoveDegenerates = false;
	FMeshNaniteSettings Nanite = S->GetNaniteSettings();
	Nanite.bEnabled = bNanite; Nanite.FallbackPercentTriangles = .004f; Nanite.FallbackTarget = ENaniteFallbackTarget::PercentTriangles; Nanite.bExplicitTangents = false;
	S->SetNaniteSettings(Nanite);
	S->CreateMeshDescription(0, MoveTemp(D));
	S->CommitMeshDescription(0);
	S->bAllowCPUAccess = false;
	// Said outright: a mesh imported over an older one would otherwise keep that one's order of materials.
	S->GetSectionInfoMap().Clear(); S->GetOriginalSectionInfoMap().Clear();
	{ FMeshSectionInfo Info(0); S->GetSectionInfoMap().Set(0, 0, Info); S->GetOriginalSectionInfoMap().Set(0, 0, Info); }
	S->Build(true);
	S->PostEditChange();
	UE_LOG(LogTemp, Display, TEXT("Sandstone: %s has %d Nanite triangles of %d"), *Name, S->GetNumNaniteTriangles(), NF);
	const bool bKept = Keep(S);
	S->ClearFlags(RF_Standalone | RF_Public); S->GetPackage()->ClearFlags(RF_Standalone);
	return bKept;
}

// A material whose whole body is one function in Shaders/SandRock.ush.
struct FMaker
{
	UMaterial* M;
	UMaterialExpressionCustom* Body;
	UMaterialExpressionCustom* Lift = nullptr;   // moves the surface itself, where there is one
	int32 Row = 0;

	FMaker(const TCHAR* Name, const TCHAR* Code)
	{
		M = Fresh<UMaterial>(Name);
		M->PreEditChange(nullptr);
		M->GetExpressionCollection().Empty();
		Body = Node<UMaterialExpressionCustom>();
		Body->Inputs.Reset();
		Body->Code = Code; Body->Description = Name; Body->OutputType = CMOT_Float3; Body->IncludeFilePaths = { TEXT("/Project/SandRock.ush") };
	}
	template <class T> T* Node()
	{
		T* E = NewObject<T>(M);
		E->MaterialExpressionEditorX = -400; E->MaterialExpressionEditorY = 120 * Row++; E->Material = M;
		M->GetExpressionCollection().AddExpression(E);
		return E;
	}
	void In(const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& I = Body->Inputs.AddDefaulted_GetRef();
		I.InputName = Name; I.Input.Connect(Output, From);
	}
	void Tex(const TCHAR* Name, const TCHAR* Asset, EMaterialSamplerType Type = SAMPLERTYPE_LinearColor)
	{
		auto* E = Node<UMaterialExpressionTextureObject>();
		E->Texture = Existing<UTexture>(Asset); E->SamplerType = Type;
		In(Name, E);
	}
	void Live(const TCHAR* Name, UTexture* Stand)
	{
		auto* E = Node<UMaterialExpressionTextureObjectParameter>();
		E->ParameterName = Name; E->Texture = Stand; E->SamplerType = SAMPLERTYPE_LinearColor;
		In(Name, E);
	}
	void Shared(const TCHAR* Name)
	{
		auto* E = Node<UMaterialExpressionCollectionParameter>();
		E->Collection = Existing<UMaterialParameterCollection>(TEXT("MPC_Sandstone")); E->ParameterName = Name; E->ParameterId = E->Collection->GetParameterId(Name);
		In(Name, E);
	}
	UMaterialExpression* Turn(UMaterialExpression* From, int32 Output, EMaterialVectorCoordTransformSource A, EMaterialVectorCoordTransform B)
	{
		auto* E = Node<UMaterialExpressionTransform>();
		E->Input.Connect(Output, From); E->TransformSourceType = A; E->TransformType = B;
		return E;
	}
	bool Finish(bool bInLocal)
	{
		auto Out = [&](const TCHAR* Name, ECustomMaterialOutputType Type) { FCustomOutput& O = Body->AdditionalOutputs.AddDefaulted_GetRef(); O.OutputName = Name; O.OutputType = Type; };
		Body->AdditionalOutputs.Reset();
		Out(TEXT("OutNormal"), CMOT_Float3); Out(TEXT("OutRough"), CMOT_Float1); Out(TEXT("OutGlow"), CMOT_Float3); Out(TEXT("OutSpecular"), CMOT_Float1); Out(TEXT("OutMask"), CMOT_Float1); Out(TEXT("OutDepth"), CMOT_Float1);
		Body->RebuildOutputs();
		auto* E = M->GetEditorOnlyData();
		E->BaseColor.Connect(0, Body);
		if (bInLocal) E->Normal.Connect(0, Turn(Body, 1, TRANSFORMSOURCE_Local, TRANSFORM_World)); else E->Normal.Connect(1, Body);
		E->Roughness.Connect(2, Body); E->EmissiveColor.Connect(3, Body); E->Specular.Connect(4, Body);
		if (Lift) { E->WorldPositionOffset.Connect(0, Turn(Lift, 0, TRANSFORMSOURCE_Local, TRANSFORM_World)); }
		else { M->BlendMode = BLEND_Masked; M->OpacityMaskClipValue = .5f; E->OpacityMask.Connect(5, Body); E->PixelDepthOffset.Connect(6, Body); }
		M->bTangentSpaceNormal = false;
		bool bRecompile = false;
		if (!Lift) M->SetMaterialUsage(bRecompile, MATUSAGE_Nanite);
		M->PostEditChange();
		FMaterialResource* Resource = M->GetMaterialResource(GMaxRHIShaderPlatform);
		if (Resource) { Resource->FinishCompilation(); for (const FString& Error : Resource->GetCompileErrors()) UE_LOG(LogTemp, Error, TEXT("Sandstone: %s: %s"), *M->GetName(), *Error); }
		return Keep(M);
	}
};

bool Materials()
{
	auto* C = Existing<UMaterialParameterCollection>(TEXT("MPC_Sandstone"));
	if (!C)
	{
		C = Fresh<UMaterialParameterCollection>(TEXT("MPC_Sandstone"));
		for (const TCHAR* Name : { TEXT("Amber"), TEXT("Copper"), TEXT("Teal"), TEXT("Fill"), TEXT("Rock"), TEXT("Front"), TEXT("KeyBody"), TEXT("KeySea"), TEXT("Sea"), TEXT("Spare") })
		{
			FCollectionVectorParameter V; V.ParameterName = Name; V.DefaultValue = FLinearColor(.5f, .5f, .5f, 1); V.Id = FGuid::NewGuid();
			C->VectorParameters.Add(V);
		}
		C->PostEditChange();
		if (!Keep(C)) return false;
	}
	bool bAll = true;
	{
		FMaker K(TEXT("M_MonolithSandstone"), TEXT("return SandBody(Local, LocalN, Paint, Edge, View, Body, BodySampler, SandN, SandNSampler, SandM, SandMSampler, BedN, BedNSampler, BedM, BedMSampler, Amber, Copper, Teal, Fill, Rock, Front, KeyBody, OutNormal, OutRough, OutGlow, OutSpecular, OutMask, OutDepth);"));
		K.In(TEXT("Local"), K.Node<UMaterialExpressionLocalPosition>());
		K.In(TEXT("LocalN"), K.Turn(K.Node<UMaterialExpressionVertexNormalWS>(), 0, TRANSFORMSOURCE_World, TRANSFORM_Local));
		auto* Paint = K.Node<UMaterialExpressionVertexColor>();
		K.In(TEXT("Paint"), Paint, 0); K.In(TEXT("Edge"), Paint, 4);
		K.In(TEXT("View"), K.Turn(K.Node<UMaterialExpressionCameraVectorWS>(), 0, TRANSFORMSOURCE_World, TRANSFORM_Local));
		K.Tex(TEXT("Body"), TEXT("T_Body"));
		K.Tex(TEXT("SandN"), TEXT("T_SandNormal"), SAMPLERTYPE_Normal); K.Tex(TEXT("SandM"), TEXT("T_SandMask"));
		K.Tex(TEXT("BedN"), TEXT("T_StrataNormal"), SAMPLERTYPE_Normal); K.Tex(TEXT("BedM"), TEXT("T_StrataMask"));
		for (const TCHAR* Name : { TEXT("Amber"), TEXT("Copper"), TEXT("Teal"), TEXT("Fill"), TEXT("Rock"), TEXT("Front"), TEXT("KeyBody") }) K.Shared(Name);
		bAll &= K.Finish(true);
	}
	{
		FMaker K(TEXT("M_ReliefSandOcean"), TEXT("return SandSea(UV, View, Topo, TopoSampler, State, StateSampler, Bands, BandsSampler, SandN, SandNSampler, SandM, SandMSampler, Amber, Copper, Teal, Fill, Rock, Sea, KeySea, OutNormal, OutRough, OutGlow, OutSpecular, OutMask, OutDepth);"));
		K.In(TEXT("UV"), K.Node<UMaterialExpressionTextureCoordinate>()); K.In(TEXT("View"), K.Node<UMaterialExpressionCameraVectorWS>());
		K.Live(TEXT("Topo"), Existing<UTexture2D>(TEXT("T_Bands"))); K.Live(TEXT("State"), Existing<UTexture2D>(TEXT("T_Bands")));
		K.Tex(TEXT("Bands"), TEXT("T_Bands"));
		K.Tex(TEXT("SandN"), TEXT("T_SandNormal"), SAMPLERTYPE_Normal); K.Tex(TEXT("SandM"), TEXT("T_SandMask"));
		for (const TCHAR* Name : { TEXT("Amber"), TEXT("Copper"), TEXT("Teal"), TEXT("Fill"), TEXT("Rock"), TEXT("Sea"), TEXT("KeySea") }) K.Shared(Name);
		auto* Main = K.Body;
		K.Body = K.Lift = K.Node<UMaterialExpressionCustom>();
		K.Lift->Inputs.Reset(); K.Lift->Code = TEXT("return SeaLift(UV, Topo, TopoSampler);"); K.Lift->Description = TEXT("Lift"); K.Lift->OutputType = CMOT_Float3; K.Lift->IncludeFilePaths = { TEXT("/Project/SandRock.ush") };
		K.In(TEXT("UV"), K.Node<UMaterialExpressionTextureCoordinate>()); K.Live(TEXT("Topo"), Existing<UTexture2D>(TEXT("T_Bands")));
		K.Body = Main;
		bAll &= K.Finish(true);
	}
	return bAll;
}
}
#endif

int32 USandstoneImportCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString Only;
	FParse::Value(*Params, TEXT("Only="), Only, false);
	auto Want = [&](const TCHAR* Part) { return Only.IsEmpty() || Only.Contains(Part); };
	bool bAll = true;
	if (Want(TEXT("textures")))
	{
		bAll &= Texture(TEXT("T_SandNormal"), TC_Normalmap, TA_Wrap) && Texture(TEXT("T_StrataNormal"), TC_Normalmap, TA_Wrap);
		bAll &= Texture(TEXT("T_SandMask"), TC_BC7, TA_Wrap) && Texture(TEXT("T_StrataMask"), TC_BC7, TA_Wrap);
		bAll &= Texture(TEXT("T_Bands"), TC_VectorDisplacementmap, TA_Wrap) && Texture(TEXT("T_Wisps"), TC_Grayscale, TA_Clamp);
		bAll &= Volume();
	}
	if (Only.Contains(TEXT("volume"))) bAll &= Volume();
	if (Want(TEXT("materials"))) bAll &= Materials();
	if (Want(TEXT("meshes")))
	{
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *(Raw() / TEXT("*.mesh")), true, false);
		FString Prefix;
		FParse::Value(*Params, TEXT("Mesh="), Prefix);
		// -Part=i -Of=n takes every nth mesh, so several processes can share the work.
		int32 Part = 0, Of = 1, At = 0;
		FParse::Value(*Params, TEXT("Part="), Part); FParse::Value(*Params, TEXT("Of="), Of);
		Names.Sort();
		for (const FString& File : Names)
		{
			if ((!Prefix.IsEmpty() && !File.StartsWith(Prefix)) || At++ % FMath::Max(1, Of) != Part) continue;
			bAll &= Mesh(FPaths::GetBaseFilename(File), !File.StartsWith(TEXT("Sea")));
			CollectGarbage(RF_NoFlags);
		}
		const FString Folder = FPaths::ProjectContentDir() / TEXT("OceanicV3");
		for (const TCHAR* File : { TEXT("Emitters.bin") }) IFileManager::Get().Copy(*(Folder / File), *(Raw() / File));
	}
	UE_LOG(LogTemp, Display, TEXT("Sandstone: import %s"), bAll ? TEXT("complete") : TEXT("FAILED"));
	return bAll ? 0 : 1;
#else
	return 1;
#endif
}
