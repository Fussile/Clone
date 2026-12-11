#include "SurvivalHUD.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "TextureResource.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalArsenal.h"
#include "SurvivalWheelDirection.h"
#include "SurvivalCharacter.h"
#include "SurvivalWorldState.h"
#include "SurvivalInventoryMenu.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalWorldDoor.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"

namespace
{
const FLinearColor Panel(0.019f, 0.025f, 0.029f, 0.9f);
const FLinearColor Alloy(0.88f, 0.47f, 0.25f);
const FLinearColor Track(0.10f, 0.12f, 0.13f, 1.0f);
const FLinearColor Cyan(0.42f, 0.88f, 1.0f);
const FLinearColor Muted(0.72f, 0.76f, 0.78f);
const FLinearColor Blocked(1.0f, 0.51f, 0.36f);
}

void ASurvivalHUD::BeginPlay()
{
    Super::BeginPlay();
    RegionChart = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/Crossroads/Interface/T_UI_CrossroadsMap.T_UI_CrossroadsMap"));
    ModernToolsAtlas = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/Crossroads/Interface/T_UI_ModernTools.T_UI_ModernTools"));
    FieldWorkshopAtlas = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Art/Crossroads/Interface/T_UI_FieldWorkshop.T_UI_FieldWorkshop"), nullptr, LOAD_NoWarn);
    WorkshopAtlas = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Art/Crossroads/Interface/T_UI_WorkshopItems.T_UI_WorkshopItems"), nullptr, LOAD_NoWarn);
    FieldAtlas = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Art/Crossroads/Interface/T_UI_FieldWeapons.T_UI_FieldWeapons"));
    FirearmAtlas = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Art/Crossroads/Interface/T_UI_Firearms.T_UI_Firearms"));
    ItemAtlas = LoadObject<UTexture2D>(nullptr,
        TEXT("/Game/Art/Crossroads/Interface/T_UI_ItemAtlas.T_UI_ItemAtlas"), nullptr, LOAD_NoWarn);
    ServiceItemsAtlas = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Art/Crossroads/Interface/T_UI_ServiceItems.T_UI_ServiceItems"));
    for (int32 Model : {3, DesertEagleModel, PumpShotgunModel})
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Interface/T_UI_%s.T_UI_%s"), Arsenal[Model].Asset, Arsenal[Model].Asset);
        ServiceIcons.Add(Model, LoadObject<UTexture2D>(nullptr, *Path));
    }
    const TCHAR* PropIcons[]={TEXT("TraumaKit"),TEXT("Epinephrine"),TEXT("Amphetamines"),TEXT("Vicodin"),TEXT("EnergyDrink"),TEXT("Cigarettes"),TEXT("Beer")};
    for (int32 I=0; I<UE_ARRAY_COUNT(PropIcons); ++I)
    {
        const FString Path=FString::Printf(TEXT("/Game/Art/Crossroads/Consumables/Icons/Icon%s.Icon%s"),PropIcons[I],PropIcons[I]);
        ConsumableIcons.Add(uint8(ESurvivalItem::TraumaKit)+I,LoadObject<UTexture2D>(nullptr,*Path));
    }
    static const TCHAR* Names[] = {
        TEXT("Sidearm"), TEXT("Food"), TEXT("Water"), TEXT("Bandage"), TEXT("Timber"),
        TEXT("Stone"), TEXT("Cloth"), TEXT("Rounds"), TEXT("TimberDoor"),
        TEXT("Rifle"), TEXT("RifleRounds"), TEXT("BuilderGuide"), TEXT("ScavengerNotes"),
        TEXT("DressingSchematic"), TEXT("FieldDressing"),
        TEXT("RifleStock"), TEXT("RifleReceiver"), TEXT("RifleBarrel"), TEXT("RifleMagazine")
    };
    static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(ESurvivalItem::SidearmGrip));
    for (const TCHAR* Name : Names)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Inventory/T_Item_%s.T_Item_%s"), Name, Name);
        ItemIcons.Add(LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn));
    }
}

UTexture2D* ASurvivalHUD::GetItemIcon(ESurvivalItem Item, int32 Model) const
{
    if (Item==ESurvivalItem::SiphonKit) Item=ESurvivalItem::FilterPump;
    if (Item==ESurvivalItem::RawBenzine) Item=ESurvivalItem::FuelCell;
    if (Item >= ESurvivalItem::Bed) return nullptr;
    if (const auto* Icon=ConsumableIcons.Find(uint8(Item))) return Icon->Get();
    if (Item>=ESurvivalItem::Splint && Item<=ESurvivalItem::TraumaKit) Item=ESurvivalItem::FieldDressing;
    if (Item>ESurvivalItem::Beer && Item<ESurvivalItem::Count)
    {
        const auto* Load=FindAmmoLoad(Item);
        Item=Load && Load->Family==SurvivalImpact::Family::Shotgun ? ESurvivalItem::Shells :
            Load && Load->Family==SurvivalImpact::Family::Pistol ? ESurvivalItem::Rounds : ESurvivalItem::RifleRounds;
    }
    if (Item==ESurvivalItem::Benzine) Item=ESurvivalItem::FuelCell;
    if (Item==ESurvivalItem::PedalAssist) Item=ESurvivalItem::TouringGears;
    if (Item==ESurvivalItem::ElectricDrive) Item=ESurvivalItem::RegenBrake;
    if (Item >= ESurvivalItem::Fasteners && Item < ESurvivalItem::Count) return ServiceItemsAtlas.Get();
    if (const auto* Icon = ServiceIcons.Find(Model)) return Icon->Get();
    if (IsModernTool(Item)) return ModernToolsAtlas.Get();
    if (Item > ESurvivalItem::RawWater && IsWorkshopItem(Item)) return FieldWorkshopAtlas.Get();
    if (IsWorkshopItem(Item)) return WorkshopAtlas.Get();
    if (IsFieldWeapon(Item)) return FieldAtlas.Get();
    if (FirearmAtlas && Model >= 0 && Model < UE_ARRAY_COUNT(Arsenal)) return FirearmAtlas.Get();
    if (ItemAtlas && Item < ESurvivalItem::RifleMagazine && Item != ESurvivalItem::TimberDoor
        && Item != ESurvivalItem::RifleStock && Item != ESurvivalItem::RifleReceiver && Item != ESurvivalItem::RifleBarrel)
    {
        return ItemAtlas.Get();
    }
    const int32 Index = static_cast<int32>(Item);
    return ItemIcons.IsValidIndex(Index) ? ItemIcons[Index].Get() : nullptr;
}

FBox2f ASurvivalHUD::GetItemIconUV(ESurvivalItem Item, int32 Model) const
{
    if (Item==ESurvivalItem::SiphonKit) Item=ESurvivalItem::FilterPump;
    if (Item==ESurvivalItem::RawBenzine) Item=ESurvivalItem::FuelCell;
    if (Item >= ESurvivalItem::Bed) return FBox2f(FVector2f(0,0),FVector2f(1,1));
    if (ConsumableIcons.Contains(uint8(Item))) return FBox2f(FVector2f(0,0),FVector2f(1,1));
    if (Item>=ESurvivalItem::Splint && Item<=ESurvivalItem::TraumaKit) Item=ESurvivalItem::FieldDressing;
    if (Item>ESurvivalItem::Beer && Item<ESurvivalItem::Count)
    {
        const auto* Load=FindAmmoLoad(Item);
        Item=Load && Load->Family==SurvivalImpact::Family::Shotgun ? ESurvivalItem::Shells :
            Load && Load->Family==SurvivalImpact::Family::Pistol ? ESurvivalItem::Rounds : ESurvivalItem::RifleRounds;
    }
    if (Item==ESurvivalItem::Benzine) Item=ESurvivalItem::FuelCell;
    if (Item==ESurvivalItem::PedalAssist) Item=ESurvivalItem::TouringGears;
    if (Item==ESurvivalItem::ElectricDrive) Item=ESurvivalItem::RegenBrake;
    if (Item >= ESurvivalItem::Fasteners && Item < ESurvivalItem::Count)
    {
        const int32 Cell = static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::Fasteners);
        const FVector2f Start((Cell % 4) * .25f, (Cell / 4) * .5f);
        return FBox2f(Start, Start + FVector2f(.25f,.5f));
    }
    if (ServiceIcons.Contains(Model)) return FBox2f(FVector2f(0,0), FVector2f(1,1));
    if (IsModernTool(Item))
    {
        const int32 Cell = static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::Pick);
        return FBox2f(FVector2f(Cell*.2f,0),FVector2f((Cell+1)*.2f,1));
    }
    if (Item > ESurvivalItem::RawWater && IsWorkshopItem(Item))
    {
        const int32 Cell = static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::StrainedWater);
        const FVector2f Start((Cell % 8) * .125f, (Cell / 8) * .125f);
        return FBox2f(Start, Start + FVector2f(.125f, .125f));
    }
    if (IsWorkshopItem(Item))
    {
        const int32 Cell = WorkshopIndex(Item);
        const FVector2f Start((Cell % 4) * .25f, (Cell / 4) * .25f);
        return FBox2f(Start, Start + FVector2f(.25f, .25f));
    }
    if (IsFieldWeapon(Item))
    {
        const int32 Cell = static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::PrimitiveBow);
        return FBox2f(FVector2f(Cell * .2f, 0), FVector2f((Cell + 1) * .2f, 1));
    }
    if (FirearmAtlas && Model >= 0 && Model < UE_ARRAY_COUNT(Arsenal))
    {
        const FVector2f Start((Model % 4) * .25f, (Model / 4) * .25f);
        return FBox2f(Start, Start + FVector2f(.25f, .25f));
    }
    if (ItemAtlas && GetItemIcon(Item) == ItemAtlas.Get())
    {
        const int32 Cell = static_cast<int32>(Item);
        const FVector2f Start((Cell % 5) * 100.f / 512.f, (Cell / 5) * 96.f / 512.f);
        return FBox2f(Start, Start + FVector2f(100.f / 512.f, 96.f / 512.f));
    }
    return FBox2f(FVector2f(0.0f, 0.0f), FVector2f(1.0f, 1.0f));
}

void ASurvivalHUD::SetInventoryVisible(ASurvivalCharacter& Character, bool bVisible)
{
    if (bVisible == InventoryWidget.IsValid()) return;
    RemoveMenuRoot();
    if (bVisible) InventoryWidget = SNew(SSurvivalInventoryMenu).Player(&Character).HUD(this);
    else InventoryWidget.Reset();
    RefreshMenuRoot(bVisible ? InventoryWidget : LootWidget);
}

void ASurvivalHUD::SetLootVisible(ASurvivalCharacter& Character, bool bVisible)
{
    if (bVisible == LootWidget.IsValid()) return;
    RemoveMenuRoot();
    if (bVisible) LootWidget = MakeSurvivalLootGrid(Character, *this);
    else LootWidget.Reset();
    RefreshMenuRoot(bVisible ? LootWidget : InventoryWidget);
}

void ASurvivalHUD::RefreshMenuRoot(const TSharedPtr<SWidget>& Focus)
{
    ULocalPlayer* LocalPlayer = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
    UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    if (!Viewport) return;

    const bool bVisible = Focus.IsValid();
    if (bVisible)
    {
        auto Panels = SNew(SHorizontalBox);
        if (LootWidget)
            Panels->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12)[LootWidget.ToSharedRef()];
        if (InventoryWidget)
            Panels->AddSlot().AutoWidth().VAlign(VAlign_Center)[InventoryWidget.ToSharedRef()];
        MenuRoot = SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[Panels];
        Viewport->AddViewportWidgetForPlayer(LocalPlayer, MenuRoot.ToSharedRef(), 10);

        FInputModeGameAndUI Mode;
        Mode.SetWidgetToFocus(Focus);
        Mode.SetHideCursorDuringCapture(false);
        PlayerOwner->SetInputMode(Mode);
    }
    else
    {
        PlayerOwner->SetInputMode(FInputModeGameOnly());
    }

    if (bMenuInputActive != bVisible)
    {
        bMenuInputActive = bVisible;
        PlayerOwner->bShowMouseCursor = bVisible;
        PlayerOwner->SetIgnoreLookInput(bVisible);
    }

    const bool bBlockMovement = InventoryWidget.IsValid() && !LootWidget.IsValid();
    if (bMenuBlocksMovement != bBlockMovement)
    {
        bMenuBlocksMovement = bBlockMovement;
        PlayerOwner->SetIgnoreMoveInput(bBlockMovement);
    }
}

void ASurvivalHUD::RemoveMenuRoot()
{
    if (MenuRoot && PlayerOwner)
    {
        if (ULocalPlayer* LocalPlayer = PlayerOwner->GetLocalPlayer(); LocalPlayer && LocalPlayer->ViewportClient)
            LocalPlayer->ViewportClient->RemoveViewportWidgetForPlayer(LocalPlayer, MenuRoot.ToSharedRef());
    }
    MenuRoot.Reset();
}

void ASurvivalHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CloseRegionMap();
    RemoveMenuRoot();
    if (PlayerOwner)
    {
        if (bMenuInputActive)
        {
            PlayerOwner->bShowMouseCursor = false;
            PlayerOwner->SetIgnoreLookInput(false);
            PlayerOwner->SetInputMode(FInputModeGameOnly());
        }
        if (bMenuBlocksMovement) PlayerOwner->SetIgnoreMoveInput(false);
    }
    Super::EndPlay(EndPlayReason);
}

void ASurvivalHUD::DrawHotbar(const ASurvivalCharacter& Character)
{
    constexpr float SlotSize = 55.0f;
    constexpr float Gap = 4.0f;
    const float Start = (Canvas->SizeX - (SlotSize + Gap) * ASurvivalCharacter::HotbarSize + Gap) * 0.5f;
    const float Y = Canvas->SizeY - SlotSize - 18.0f;
    for (int32 Index = 0; Index < ASurvivalCharacter::HotbarSize; ++Index)
    {
        const float X = Start + Index * (SlotSize + Gap);
        const bool bSelected = Index == Character.GetActiveHotbarSlot();
        if (bSelected)
        {
            DrawRect(Alloy, X - 1.0f, Y - 1.0f, SlotSize + 2.0f, SlotSize + 2.0f);
        }
        DrawRect(Panel, X, Y, SlotSize, SlotSize);
        const ESurvivalItem Item = Character.GetHotbarItem(Index);
        const int32 Count = Character.GetToolbeltCount(Index);
        const int32 Model = Character.GetFirearmModel(Character.GetToolbeltWeaponId(Index));
        if (UTexture2D* Icon = GetItemIcon(Item, Model))
        {
            const FBox2f UV = GetItemIconUV(Item, Model);
            const FVector2f Size = UV.GetSize();
            DrawTexture(Icon, X + 7.0f, Y + 7.0f, 40.0f, 40.0f, UV.Min.X, UV.Min.Y, Size.X, Size.Y,
                FLinearColor(1, 1, 1, Count > 0 ? 1.0f : 0.25f));
        }
        DrawText(FString::FromInt(Index + 1), bSelected ? Alloy : Muted, X + 5.0f, Y + 3.0f);
        if (Item != ESurvivalItem::None)
        {
            DrawText(FString::FromInt(Count), FLinearColor::White, X + 35.0f, Y + 36.0f);
        }
    }
    const int32 ActiveSlot = Character.GetActiveHotbarSlot();
    const FString Active = Character.GetInstanceLabel(Character.GetHotbarItem(ActiveSlot), Character.GetToolbeltWeaponId(ActiveSlot));
    float LabelWidth = 0.0f;
    float LabelHeight = 0.0f;
    GetTextSize(Active, LabelWidth, LabelHeight);
    DrawText(Active, FLinearColor::White, (Canvas->SizeX - LabelWidth) * 0.5f, Y - LabelHeight - 7.0f);
}

void ASurvivalHUD::DrawAmmoWheel(const ASurvivalCharacter& Character)
{
    using Load = SurvivalImpact::Load;
    const auto Options = Character.GetAmmoWheelItems();
    const int32 Selected = Character.GetAmmoWheelSelection();
    const float Scale = FMath::Clamp(Canvas->SizeY / 900.f, .75f, 1.5f);
    for (int32 Index = 0; Index < Options.Num(); ++Index)
    {
        const auto* Option = FindAmmoLoad(Options[Index]);
        if (!Option) continue;
        const auto Dir = SurvivalWheelDirection::Icon(Index, Options.Num());
        const float X = Canvas->SizeX * .5f + float(Dir.X) * 53.f * Scale;
        const float Y = Canvas->SizeY * .5f + float(Dir.Y) * 53.f * Scale;
        const bool Available = Character.GetItemCount(Option->Item) > 0;
        const FLinearColor Ink = Available ? FLinearColor(.94f,.88f,.73f) : FLinearColor(.47f,.48f,.45f);
        const FLinearColor Paper(.016f,.018f,.016f,.91f);
        const auto Box = [&](float Left, float Top, float W, float H, FLinearColor Color)
        {
            DrawRect(Color, X+Left*Scale, Y+Top*Scale, W*Scale, H*Scale);
        };
        const auto Stroke = [&](float AX, float AY, float BX, float BY)
        {
            DrawLine(X+AX*Scale,Y+AY*Scale,X+BX*Scale,Y+BY*Scale,Ink,2.f*Scale);
        };
        if (Index == Selected) Box(-19,-23,38,46,Alloy);
        Box(-17,-21,34,42,Paper);
        Box(-5,-1,10,6,Ink);
        Box(-7,5,14,2,Ink);

        const TCHAR* Mark = TEXT("");
        switch (Option->Load)
        {
        case Load::FMJ:
            Mark = TEXT("FMJ");
            Stroke(-4,-1,-3,-7); Stroke(-3,-7,0,-10); Stroke(0,-10,3,-7); Stroke(3,-7,4,-1);
            break;
        case Load::HP:
            Mark = TEXT("HP");
            Stroke(-4,-1,-4,-9); Stroke(-4,-9,0,-5); Stroke(0,-5,4,-9); Stroke(4,-9,4,-1);
            break;
        case Load::AP: case Load::API: case Load::APIHE:
            Mark = Option->Load == Load::AP ? TEXT("AP") : Option->Load == Load::API ? TEXT("AP-I") : TEXT("APIHE");
            Stroke(-4,-1,0,-12); Stroke(0,-12,4,-1);
            if (Option->Load != Load::AP) Box(-5,0,10,1.5f,Paper);
            if (Option->Load == Load::APIHE) Box(-5,3,10,1.5f,Paper);
            break;
        case Load::Slug:
            Mark = TEXT("SLUG");
            Box(-4,-10,8,8,Ink);
            break;
        case Load::Buckshot:
            Mark = TEXT("BUCK");
            Box(-2,-12,4,4,Ink); Box(-6,-6,4,4,Ink); Box(2,-6,4,4,Ink);
            break;
        case Load::Incendiary:
            Mark = TEXT("FIRE");
            Stroke(-5,-2,-1,-9); Stroke(-1,-9,0,-5); Stroke(0,-5,4,-13); Stroke(4,-13,4,-2);
            break;
        }
        float Width=0.f, Height=0.f;
        const float TextScale = .72f * Scale;
        GetTextSize(Mark,Width,Height,nullptr,TextScale);
        DrawText(Mark,Ink,X-Width*.5f,Y+13.f*Scale-Height*.5f,nullptr,TextScale);
    }
}

void ASurvivalHUD::DrawRifleScope(const ASurvivalCharacter& Character, float CenterX, float CenterY)
{
    const float OpenBlend = Character.GetOpenSightBlend();
    const float Blend = OpenBlend > 0.f ? OpenBlend : Character.GetScopeBlend();
    FVector Eye, Right, Up;
    if (Blend <= .05f || !Character.GetLensAperture(Eye, Right, Up)) return;
    const FVector Screen = Project(Eye), RightScreen = Project(Right), UpScreen = Project(Up);
    if (Screen.Z <= 0.f || RightScreen.Z <= 0.f || UpScreen.Z <= 0.f) return;
    const FVector2D Origin(Screen.X, Screen.Y);
    const FVector2D X(RightScreen.X-Screen.X, RightScreen.Y-Screen.Y);
    const FVector2D Y(Screen.X-UpScreen.X, Screen.Y-UpScreen.Y);
    const double Det = X.X*Y.Y - X.Y*Y.X;
    if (FMath::Abs(Det) < 1.) return;
    const float Radius = FMath::Min(X.Size(), Y.Size());
    const float Opacity = FMath::SmoothStep(.35f, .95f, Blend);
    if (OpenBlend > 0.f)
    {
        FVector Camera;
        FRotator Facing;
        PlayerOwner->GetPlayerViewPoint(Camera, Facing);
        const FVector Aim = Project(Camera + Character.WeaponAimDirection()*10000.);
        const FVector2D Offset = FVector2D(Aim.X, Aim.Y) - Origin;
        const FVector2D UV((Offset.X*Y.Y - Offset.Y*Y.X)/Det, (X.X*Offset.Y - X.Y*Offset.X)/Det);
        if (UV.SizeSquared() >= .85 || Aim.Z <= 0.f) return;
        const FLinearColor Red(1.f, .043f, .012f, Opacity);
        const float Dot = FMath::Clamp(Radius*.07f, 1.f, 2.25f);
        DrawRect(Red, Aim.X-Dot, Aim.Y-Dot, Dot*2.f, Dot*2.f);
        if (Character.HasHolographicReticle() && UV.Size() < .70)
        {
            const float Ring = Radius*.20f;
            for (int32 I=0; I<32; ++I)
            {
                const double A = 2.*PI*I/32, B = 2.*PI*(I+1)/32;
                DrawLine(Aim.X+Ring*FMath::Cos(A), Aim.Y+Ring*FMath::Sin(A),
                         Aim.X+Ring*FMath::Cos(B), Aim.Y+Ring*FMath::Sin(B), Red, 1.f);
            }
        }
        return;
    }
    const auto* Lens = Character.GetScopeTexture();
    if (!Lens || !Lens->GetResource() || Opacity <= 0.f) return;
    CenterX = Screen.X;
    CenterY = Screen.Y;
    constexpr int32 Segments = 64;
    TArray<FCanvasUVTri> Disc;
    Disc.Reserve(Segments);
    const FVector2D UVCenter(.5,.5);
    FVector2D Previous(1.,0.);
    const FLinearColor Tint(1.f,1.f,1.f,Opacity);
    for (int32 Index=1; Index<=Segments; ++Index)
    {
        const double Angle = 2.*PI*Index/Segments;
        const FVector2D Next(FMath::Cos(Angle),FMath::Sin(Angle));
        auto& Tri = Disc.AddDefaulted_GetRef();
        Tri.V0_Pos = Origin;
        Tri.V1_Pos = Origin + X*Previous.X + Y*Previous.Y;
        Tri.V2_Pos = Origin + X*Next.X + Y*Next.Y;
        Tri.V0_UV = UVCenter;
        Tri.V1_UV = UVCenter + Previous*.5;
        Tri.V2_UV = UVCenter + Next*.5;
        Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = Tint;
        Previous = Next;
    }
    FCanvasTriangleItem LensDisc(Disc,Lens->GetResource());
    LensDisc.BlendMode = SE_BLEND_Opaque;
    Canvas->DrawItem(LensDisc);
    const FLinearColor Lip(.012f,.015f,.018f,Opacity);
    for (const auto& Tri : Disc)
        DrawLine(Tri.V1_Pos.X, Tri.V1_Pos.Y, Tri.V2_Pos.X, Tri.V2_Pos.Y, Lip, FMath::Max(1.f, Radius*.052f));
    const FLinearColor Reticle(0.018f, 0.022f, 0.021f, Opacity);
    const auto LineOnGlass = [&](double StartX, double StartY, double EndX, double EndY, float Width)
    {
        const FVector2D A = Origin + X*StartX + Y*StartY;
        const FVector2D B = Origin + X*EndX + Y*EndY;
        DrawLine(A.X, A.Y, B.X, B.Y, Reticle, Width);
    };
    LineOnGlass(-.80, 0., .80, 0., 1.3f);
    LineOnGlass(0., -.80, 0., .80, 1.3f);
    for (int32 Mark = 1; Mark <= 4; ++Mark)
    {
        const double Width = Mark % 2 == 0 ? .052 : .029;
        LineOnGlass(-Width, .12*Mark, Width, .12*Mark, 1.3f);
    }
    DrawRect(FLinearColor(0.92f, 0.38f, 0.24f, Opacity), CenterX - 1.2f, CenterY - 1.2f, 2.4f, 2.4f);
}

void ASurvivalHUD::DrawHUD()
{
    Super::DrawHUD();
    const ASurvivalCharacter* Character = PlayerOwner ? Cast<ASurvivalCharacter>(PlayerOwner->GetPawn()) : nullptr;
    if (MapRoot)
    {
        if (Character && Character == MapPlayer.Get() && Character->GetHealthPoints() > 0) return;
        CloseRegionMap();
    }
    if (!Canvas || !Character)
    {
        return;
    }

    const float CenterX = Canvas->SizeX * 0.5f;
    const float CenterY = Canvas->SizeY * 0.5f;
    const bool bScoped = Character->GetScopeBlend() > 0.f || Character->GetOpenSightBlend() > 0.f;
    if (bScoped && !Character->IsInventoryOpen() && !Character->HasOpenContainer())
        DrawRifleScope(*Character, CenterX, CenterY);
    const FString Fit=Character->AttachmentFitSummary();
    if (!Fit.IsEmpty())
    {
        TArray<FString> Lines; Fit.ParseIntoArrayLines(Lines,false);
        const float Y=Canvas->SizeY-145.f;
        DrawRect(FLinearColor(0,0,0,.78f),12,Y,760,128);
        for (int32 I=0; I<Lines.Num(); ++I) DrawText(Lines[I],FLinearColor::White,24,Y+6+I*22);
        return;
    }
    if (!Character->GetAmmoWheelItems().IsEmpty()) DrawAmmoWheel(*Character);
    else if (!bScoped && !Character->IsAimingSidearm() && !Character->IsInventoryOpen() && !Character->HasOpenContainer())
    {
        FVector2D Dot(CenterX, CenterY);
        if (SurvivalFear::Handling(Character->GetFear()) > 0.f)
        {
            FVector Eye;
            FRotator View;
            PlayerOwner->GetPlayerViewPoint(Eye, View);
            const FVector Screen = Project(Eye + Character->WeaponAimDirection() * 10000.);
            Dot = FVector2D(Screen.X, Screen.Y);
        }
        DrawRect(FLinearColor::White, Dot.X - 1.5f, Dot.Y - 1.5f, 3.0f, 3.0f);
    }
    if (Character->ShowHitMarker())
    {
        for (const float X : {-1.0f, 1.0f})
        {
            for (const float Y : {-1.0f, 1.0f})
            {
                DrawLine(CenterX + X * 4.0f, CenterY + Y * 4.0f,
                    CenterX + X * 9.0f, CenterY + Y * 9.0f, Cyan, 1.5f);
            }
        }
    }

    if (Character->IsHeadUnderwater())
        DrawRect(FLinearColor(.025f, .20f, .22f, .24f), 0, 0, Canvas->SizeX, Canvas->SizeY);

    const FSurvivalVitals& Vitals = Character->GetVitals();
    const auto Meter = [this](float X, const TCHAR* Label, float Value, const FLinearColor& Color)
    {
        DrawRect(Panel, X, 20.0f, 89.0f, 40.0f);
        DrawText(FString::Printf(TEXT("%s  %d"), Label, FMath::CeilToInt(Value)), FLinearColor::White, X + 8.0f, 26.0f);
        DrawRect(Track, X + 8.0f, 49.0f, 73.0f, 3.0f);
        DrawRect(Color, X + 8.0f, 49.0f, 73.0f * FMath::Clamp(Value * .01f, 0.0f, 1.0f), 3.0f);
    };
    Meter(20.0f, TEXT("Health"), Character->GetHealthPoints(), Blocked);
    Meter(113.0f, TEXT("Stamina"), Vitals.Stamina, FLinearColor(.56f, .74f, .42f));
    Meter(206.0f, Vitals.Hunger < 0 ? TEXT("Starving") : Character->IsHungry() ? TEXT("Hungry") : TEXT("Food"), FMath::Max(0.f, Vitals.Hunger), Alloy);
    Meter(299.0f, TEXT("Water"), Vitals.Thirst, Cyan);

    if (Character->IsHeadUnderwater() || Character->GetOxygenPercent() < 100)
        Meter(392.0f, TEXT("O2"), Character->GetOxygenPercent(),
              Character->GetOxygenPercent() <= 25 ? Blocked : Cyan);
    if (Character->GetWaterIllness() > 0)
        DrawText(FString::Printf(TEXT("Waterborne illness  %ds"), FMath::CeilToInt(Character->GetWaterIllness())),
            Blocked, 22.f, 66.f);
    if (Character->GetWetnessPercent() > 0)
        Meter(Character->IsHeadUnderwater() || Character->GetOxygenPercent() < 100 ? 485.0f : 392.0f,
              TEXT("Wet"), Character->GetWetnessPercent(), Cyan);

    if (Character->GetFear() >= 13)
    {
        const int32 WaterMeters = int32(Character->IsHeadUnderwater() || Character->GetOxygenPercent() < 100)
            + int32(Character->GetWetnessPercent() > 0);
        Meter(392.f + 93.f * WaterMeters, TEXT("Fear"), Character->GetFear(), FLinearColor(.77f,.48f,.65f));
    }

    const float Right = Canvas->SizeX - 20.0f;
    if (const auto* State = GetWorld()->GetGameState<ASurvivalWorldState>())
    {
        using namespace SurvivalClimate;
        const double CalendarMinute = State->GetCalendarMinute();
        const int32 Minutes = FMath::FloorToInt32(CalendarMinute);
        const FVector Position = Character->GetActorLocation();
        const int32 Temperature = FMath::RoundToInt32(State->GetAmbientTemperature(Position));
        const TCHAR* SeasonNames[] = {TEXT("Fall"), TEXT("Winter"), TEXT("Spring"), TEXT("Summer")};
        const auto Weather = State->WeatherAt(Position);
        const double Strengths[] = {.12, Weather.Rain, Weather.Snow, Weather.Dust, Weather.Fog};
        const TCHAR* WeatherNames[] = {TEXT("Clear"), TEXT("Rain"), TEXT("Snow"), TEXT("Dust storm"), TEXT("Fog")};
        int32 Strongest = 0;
        for (int32 Index = 1; Index < UE_ARRAY_COUNT(Strengths); ++Index)
            if (Strengths[Index] > Strengths[Strongest]) Strongest = Index;

        DrawRect(Panel, Right - 195.f, 20.f, 195.f, 57.f);
        DrawText(FString::Printf(TEXT("Day %d    %02d:%02d    %d C"), Minutes / MinutesPerDay + 1,
            (Minutes / 60) % 24, Minutes % 60, Temperature), FLinearColor::White, Right - 184.f, 29.f);
        DrawText(FString::Printf(TEXT("%s  /  %s"), SeasonNames[static_cast<int>(Season(CalendarMinute))],
            State->IsHordeEclipse() ? TEXT("Eclipse") : WeatherNames[Strongest]), Muted, Right - 184.f, 51.f);
    }

    if (!Character->IsInventoryOpen())
    {
        const bool bRifle = Character->HasRifle() && Character->IsRifleSelected();
        const bool bPistol = Character->HasSidearm() &&
            Character->GetHotbarItem(Character->GetActiveHotbarSlot()) == ESurvivalItem::Sidearm;
        const auto Held = Character->GetHotbarItem(Character->GetActiveHotbarSlot());
        if (IsModernTool(Held))
        {
            const FString Hint = Held == ESurvivalItem::Chainsaw
                ? FString::Printf(TEXT("Hold LMB  ·  Cut   |   Charge %d%%"), Character->GetSawCharge())
                : FString(TEXT("LMB  ·  Use tool / strike"));
            DrawText(Hint, FLinearColor::White, Right - 245.f, Canvas->SizeY - 50.f);
        }
        if (IsFieldWeapon(Held))
        {
            const auto Ammo = Held == ESurvivalItem::Crossbow ? ESurvivalItem::Bolts : ESurvivalItem::Arrows;
            const FString Status = !Character->GetWeaponAssembly(Held).IsComplete() ? FString(TEXT("Parts missing")) :
                Held == ESurvivalItem::Knife ? FString(TEXT("LMB  ·  Strike")) :
                FString::Printf(TEXT("%d %s  ·  %s"), Character->GetItemCount(Ammo), SurvivalItemName(Ammo),
                    Held == ESurvivalItem::Crossbow ? TEXT("LMB to fire") : TEXT("Hold LMB to draw"));
            DrawText(Status, FLinearColor::White, Right - 215.f, Canvas->SizeY - 50.f);
        }
        if (bRifle || bPistol)
        {
            const bool bReloading = bRifle ? Character->IsRifleReloading() : Character->IsReloading();
            DrawRect(Panel, Right - 250.0f, Canvas->SizeY - 73.0f, 250.0f, 55.0f);
            DrawText(Character->GetInstanceLabel(Held, Character->GetToolbeltWeaponId(Character->GetActiveHotbarSlot())), Muted, Right - 237.0f, Canvas->SizeY - 66.0f);
            if (!Character->GetWeaponAssembly(bRifle ? ESurvivalItem::Rifle : ESurvivalItem::Sidearm).IsComplete())
                DrawText(TEXT("Parts missing"), Muted, Right - 237.0f, Canvas->SizeY - 45.0f);
            else DrawText(FString::Printf(TEXT("%s  %d / %d%s"), SurvivalItemName(Character->ActiveAmmo()), bRifle ? Character->GetRifleAmmo() : Character->GetAmmo(),
                bRifle ? Character->GetRifleReserve() : Character->GetReserveAmmo(),
                bReloading ? TEXT("   Reloading") : TEXT("")), FLinearColor::White, Right - 237.0f, Canvas->SizeY - 45.0f);
        }
    }

    if (Character->IsDevSpeedActive())
    {
        DrawRect(Panel, Right - 196.0f, 65.0f, 196.0f, 25.0f);
        DrawText(TEXT("Dev speed 100 m/s [Caps Lock]"), Cyan, Right - 186.0f, 70.0f);
    }

    const int32 NightAlive = Character->GetLivingNightHorde();
    if (NightAlive > 0 || Character->HasHordeWarning())
    {
        const FString DefenseStatus = NightAlive > 0 ? FString::Printf(TEXT("Horde night   %d remaining"), NightAlive)
            : TEXT("Scouts spotted. Prepare for a horde after dark.");
        float Width = 0.0f;
        float Height = 0.0f;
        GetTextSize(DefenseStatus, Width, Height);
        DrawRect(Panel, 20.0f, 65.0f, Width + 20.0f, Height + 10.0f);
        DrawText(DefenseStatus, Muted, 30.0f, 70.0f);
    }
    if (Character->GetHealthPoints() <= 0)
    {
        DrawText(TEXT("Downed   [F5] Restart"), Blocked, CenterX + 14.0f, CenterY + 12.0f);
        return;
    }

    if (const float Seconds = Character->GetSearchSecondsLeft(); Seconds > 0.0f)
    {
        DrawText(FString::Printf(TEXT("Searching   %.1f s"), Seconds),
            FLinearColor::White, CenterX - 55.0f, CenterY + 55.0f);
    }
    if (Character->IsInventoryOpen() || Character->HasOpenContainer())
    {
        return;
    }
    DrawHotbar(*Character);
    const FSurvivalMaterials Inventory = Character->GetInventory();
    const FSurvivalMaterials PlannedCost = Character->GetPlannedCost();
    const bool bHasPlans = !PlannedCost.IsEmpty();
    const float PanelHeight = bHasPlans ? 74.0f : 24.0f;
    const float PanelY = Canvas->SizeY - PanelHeight - 100.0f;
    if (bHasPlans)
    {
        DrawRect(Panel, 20.f, PanelY, 322.f, PanelHeight);
        const FSurvivalMaterials Shortage = PlannedCost.MissingFrom(Inventory);
        DrawText(FString::Printf(TEXT("Plans require   %s"), *PlannedCost.ToText()), Cyan, 32.0f, PanelY + 5.0f);
        const FString Status = Shortage.IsEmpty() ? TEXT("Materials ready")
            : FString::Printf(TEXT("Still needed   %s"), *Shortage.ToText());
        DrawText(Status, Shortage.IsEmpty() ? Muted : Blocked, 32.0f, PanelY + 25.0f);
    }
    FString Controls=TEXT("[B] Build   [I] Inventory   [V] View");
#if WITH_EDITOR
    const auto HeldItem=Character->GetHotbarItem(Character->GetActiveHotbarSlot());
    if (HeldItem==ESurvivalItem::Sidearm || HeldItem==ESurvivalItem::Rifle) Controls+=TEXT("   [F7] Fit mounts");
#endif
    DrawText(Controls, Muted, 32.0f, PanelY + PanelHeight - 22.0f);

    if (Character->IsBuilding())
    {
        DrawBuildMenu(*Character);
        if (const TOptional<FSurvivalBuildPlacement> Placement = Character->FindPlacement(); Placement.IsSet())
        {
            DrawPlacement(*Placement, Placement->bClear ? Cyan : Blocked);
        }
    }

    const FSurvivalPlanTarget Target = Character->FindPlan();
    const FString Bicycle = Character->BicyclePrompt();
    const FString Field = Bicycle.IsEmpty() ? Character->FieldPrompt() : Bicycle;
    if (!Field.IsEmpty()) DrawText(Field, Cyan, CenterX + 14.0f, CenterY + 12.0f);
    else if (const FString Lift = Character->LiftPrompt(); !Lift.IsEmpty())
    {
        DrawText(Lift,FLinearColor::White,Canvas->SizeX*.40f,Canvas->SizeY*.60f);
    }
    else if (const ASurvivalWorldDoor* Door = Character->FindWorldDoor())
    {
        DrawText(Door->IsOpen() ? TEXT("[E] Close door") : TEXT("[E] Open door"),
            Cyan, CenterX + 14.0f, CenterY + 12.0f);
    }
    else if (const FSurvivalBuildPlacement* Plan = Target.GetPlan())
    {
        const FSurvivalMaterials Missing = Plan->GetPiece().Cost.MissingFrom(Inventory);
        FString Prompt = TEXT("[E] Finish   [X] Remove plan");
        FLinearColor Color = Cyan;
        if (!Missing.IsEmpty())
        {
            Prompt = FString::Printf(TEXT("Need %s   [X] Remove"), *Missing.ToText());
            Color = Blocked;
        }
        else if (!Character->CanFinish(*Plan))
        {
            Prompt = TEXT("Needs support or clearance   [X] Remove");
            Color = Blocked;
        }

        DrawText(FString::Printf(TEXT("%s   %s"), Plan->GetPiece().Name, *Plan->GetPiece().Cost.ToText()),
            FLinearColor::White, CenterX + 14.0f, CenterY + 12.0f);
        DrawText(Prompt, Color, CenterX + 14.0f, CenterY + 32.0f);
    }
    else if (const ASurvivalSupplyCrate* Crate = Character->FindSupplyCrate())
    {
        const TCHAR* Status = !Crate->HasBeenSearched() ? TEXT(" (untouched)") :
            (Crate->HasSupplies() ? TEXT("") : TEXT(" (empty)"));
        const TCHAR* Action = Crate->IsDepleted() ? TEXT("") : TEXT("Press E to search ");
        DrawText(FString::Printf(TEXT("%s%s%s"), Action, *Crate->GetLootName(), Status),
            FLinearColor::White, CenterX + 14.0f, CenterY + 12.0f);
    }
    else if (const FSurvivalFinishedPiece* Piece = Character->FindFinishedPiece())
    {
        DrawText(FString::Printf(TEXT("%s   %d / %d HP"), Piece->Placement.GetPiece().Name,
            Piece->Health, Piece->MaxHealth), FLinearColor::White, CenterX + 14.0f, CenterY + 12.0f);
        if (Character->IsBuilding())
        {
            DrawText(TEXT("[K] Dismantle"), Muted, CenterX + 14.0f, CenterY + 52.0f);
        }
        if (!Character->IsBuilding() && Piece->Door.IsValid())
        {
            DrawText(Piece->bDoorOpen ? TEXT("[E] Close door") : TEXT("[E] Open door"),
                Cyan, CenterX + 14.0f, CenterY + 32.0f);
        }
        else if (!Character->IsBuilding() && Piece->Placement.GetPiece().bDoorFrame)
        {
            const bool bHasDoor = Character->GetItemCount(ESurvivalItem::TimberDoor) > 0;
            DrawText(bHasDoor ? TEXT("[E] Install timber door") : TEXT("Craft a timber door in the pack"),
                bHasDoor ? Cyan : Muted, CenterX + 14.0f, CenterY + 32.0f);
        }
        else if (Piece->Health < Piece->MaxHealth)
        {
            const FSurvivalMaterials Cost = Piece->RepairCost();
            const bool bCanRepair = Cost.MissingFrom(Inventory).IsEmpty();
            const FString Prompt = bCanRepair ? FString::Printf(TEXT("[E] Repair for %s"), *Cost.ToText())
                : FString::Printf(TEXT("Repair needs %s"), *Cost.ToText());
            const bool bToolBonus = bCanRepair && Character->GetItemCount(ESurvivalItem::SalvageTools) > 0;
            DrawText(bToolBonus ? Prompt + TEXT("  (+50% with tools)") : Prompt, bCanRepair ? Cyan : Blocked, CenterX + 14.0f, CenterY + 32.0f);
        }
    }
}

void ASurvivalHUD::DrawBuildMenu(const ASurvivalCharacter& Character)
{
    const TConstArrayView<int32> Pieces = GetPlayerBuildPieces();
    const float X = 20.0f;
    const float Y = 106.0f;
    constexpr float Width = 298.0f;
    constexpr float Row = 24.0f;
    const float Footer = Y + 42.0f + Row * Pieces.Num();
    DrawRect(Panel, X, Y, Width, Footer - Y + 49.0f);
    DrawText(TEXT("BUILD PLAN"), Cyan, X + 12.0f, Y + 12.0f, nullptr, 1.25f);
    for (int32 Index = 0; Index < Pieces.Num(); ++Index)
    {
        const FSurvivalBuildPiece& Piece = GetSurvivalBuildPieces()[Pieces[Index]];
        const float Top = Y + 40.0f + Row * Index;
        const bool bSelected = Pieces[Index] == Character.GetSelectedPiece();
        if (bSelected)
        {
            DrawRect(FLinearColor(0.10f, 0.23f, 0.29f, 0.95f), X + 7.0f, Top, Width - 14.0f, Row);
            DrawRect(Cyan, X + 7.0f, Top, 2.0f, Row);
        }
        DrawText(Piece.Name, bSelected ? FLinearColor::White : Muted, X + 15.0f, Top + 4.0f);
        DrawText(Piece.Cost.ToText(), bSelected ? Alloy : Muted, X + 193.0f, Top + 4.0f);
    }

    DrawText(TEXT("[Scroll] Select   [R] Rotate   [B] Close"), Muted, X + 12.0f, Footer + 4.0f);
    DrawText(TEXT("[LMB] Place on ground or support"), FLinearColor::White, X + 12.0f, Footer + 24.0f);
}

void ASurvivalHUD::DrawPlacement(const FSurvivalBuildPlacement& Placement, const FLinearColor& Color)
{
    for (const FBox& Box : Placement.GetPiece().Boxes)
    {
        FVector2D Corners[8];
        bool Visible[8];
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Corners); ++Index)
        {
            const FVector Offset(Index & 1 ? Box.Max.X : Box.Min.X, Index & 2 ? Box.Max.Y : Box.Min.Y,
                Index & 4 ? Box.Max.Z : Box.Min.Z);
            const FVector Point = Placement.MeshOrigin() + Placement.Rotation.RotateVector(Offset);
            Visible[Index] = PlayerOwner->ProjectWorldLocationToScreen(Point, Corners[Index], true);
        }

        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Corners); ++Index)
        {
            for (const int32 AxisBit : {1, 2, 4})
            {
                if (!(Index & AxisBit) && Visible[Index] && Visible[Index | AxisBit])
                {
                    const FVector2D& Start = Corners[Index];
                    const FVector2D& End = Corners[Index | AxisBit];
                    DrawLine(Start.X, Start.Y, End.X, End.Y, Color, 1.5f);
                }
            }
        }
    }
}
