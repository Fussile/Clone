#include "CrossroadsWorldBake.h"
#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"

bool UCrossroadsWorldBake::BakeRegionalRelief(ALandscape* Terrain, int32 Resolution,
    const FString& DeltaFile, const FString& MergedFile)
{
    ULandscapeInfo* Info = Terrain ? Terrain->GetLandscapeInfo() : nullptr;
    int32 X1, Y1, X2, Y2;
    if (!Info || !Info->GetLandscapeExtent(X1, Y1, X2, Y2) ||
        X1 != 0 || Y1 != 0 || X2 + 1 != Resolution || Y2 + 1 != Resolution)
        return false;

    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *DeltaFile) || Bytes.Num() != Resolution * Resolution * 2)
        return false;
    TArray<uint16> Heights;
    Heights.SetNumUninitialized(Resolution * Resolution);
    FMemory::Memcpy(Heights.GetData(), Bytes.GetData(), Bytes.Num());

    // A named additive layer can be replaced after an interrupted bake without stacking relief.
    const FName Name(TEXT("Crossroads regional relief"));
    Terrain->Modify();
    if (!Terrain->GetEditLayer(Name) && Terrain->CreateLayer(Name, nullptr, false) == INDEX_NONE)
        return false;
    const ULandscapeEditLayerBase* Layer = Terrain->GetEditLayer(Name);
    if (!Layer) return false;
    bool bReliefChanged;
    {
        FHeightmapAccessor<false> Writer(Info, nullptr);
        Writer.SetEditLayer(Layer->GetGuid());
        TArray<uint16> Existing;
        Existing.SetNumZeroed(Heights.Num());
        Writer.GetDataFast(X1,Y1,X2,Y2,Existing.GetData());
        bReliefChanged = Existing != Heights;
        if (bReliefChanged)
            Writer.SetData(X1, Y1, X2, Y2, Heights.GetData(), ELandscapeLayerPaintingRestriction::None);
    }
    if (bReliefChanged) Terrain->ForceLayersFullUpdate();
    Terrain->ForceUpdateLayersContent();
    // An explicitly empty edit-layer GUID reads the final heightmap, including user sculpting.
    FLandscapeEditDataInterface Reader(Info, FGuid(), false);
    Reader.GetHeightDataFast(X1, Y1, X2, Y2, Heights.GetData(), Resolution, nullptr, nullptr);
    FMemory::Memcpy(Bytes.GetData(), Heights.GetData(), Bytes.Num());
    return FFileHelper::SaveArrayToFile(Bytes, *MergedFile);
}
