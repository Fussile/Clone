#include "CrossroadsWorldBake.h"
#include "MaterialEditingLibrary.h"
#include "Materials/MaterialExpression.h"

bool UCrossroadsWorldBake::ConnectBladeLighting(UMaterialExpression* Transmission, UMaterialExpression* Wind)
{
    // Some MaterialProperty enum entries are hidden from the editor's Python bindings.
    return Transmission && Wind &&
        UMaterialEditingLibrary::ConnectMaterialProperty(Transmission, FString(), MP_SubsurfaceColor) &&
        UMaterialEditingLibrary::ConnectMaterialProperty(Wind, FString(), MP_WorldPositionOffset);
}
