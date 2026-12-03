#include "SurvivalHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Rendering/DrawElements.h"
#include "SurvivalGroundCover.h"
#include "SurvivalOutpost.h"
#include "SurvivalCharacter.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SCrossroadsMap : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCrossroadsMap) {}
        SLATE_ARGUMENT(ASurvivalGroundCover*, Region)
        SLATE_ARGUMENT(ASurvivalCharacter*, Player)
        SLATE_ARGUMENT(UTexture2D*, Texture)
        SLATE_EVENT(FSimpleDelegate, OnClose)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Region = Args._Region;
        Player = Args._Player;
        Map.SetResourceObject(Args._Texture);
        Map.DrawAs = ESlateBrushDrawType::Image;
        Close = Args._OnClose;
        for (TActorIterator<ASurvivalOutpost> It(Args._Player->GetWorld()); It; ++It)
        {
            if (It->bPatrol) continue;
            const FVector Offset = It->GetActorLocation() - Region->GetActorLocation();
            Sites.Emplace(FVector2D(Offset.X / Region->ExtentCm.X, Offset.Y / Region->ExtentCm.Y), It->Profile < 6);
        }
        ForceVolatile(true);
    }

    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(640,640); }

    virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Key) override
    {
        if (Key.GetKey() == EKeys::M || Key.GetKey() == EKeys::Escape)
            Close.ExecuteIfBound();
        if (Key.GetKey() == EKeys::Home) Follow = true;
        return FReply::Handled();
    }

    virtual FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& Event) override
    {
        const double OldZoom = Zoom;
        const FVector2D Before = Center();
        Zoom = FMath::Clamp(Zoom * FMath::Pow(1.5, double(Event.GetWheelDelta())), 1., 8.);
        if (!Follow)
        {
            const FVector2D Cursor = (G.AbsoluteToLocal(Event.GetScreenSpacePosition()) - FVector2D(G.GetLocalSize())*.5) / Side(G);
            Pan = ClampCenter(Before + Cursor * (1./OldZoom - 1./Zoom));
        }
        return FReply::Handled();
    }

    virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
        Pan = Center();
        Follow = false;
        Last = G.AbsoluteToLocal(Event.GetScreenSpacePosition());
        return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this));
    }

    virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& Event) override
    {
        if (HasMouseCapture())
        {
            const FVector2D Here = G.AbsoluteToLocal(Event.GetScreenSpacePosition());
            Pan = ClampCenter(Pan - (Here-Last)/(Side(G)*Zoom));
            Last = Here;
        }
        return FReply::Handled();
    }

    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
    {
        return FReply::Handled().ReleaseMouseCapture();
    }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
    {
        if (!Region.IsValid() || !Player.IsValid()) return Layer;
        const double Size = Side(G);
        const FVector2D Start = (FVector2D(G.GetLocalSize()) - FVector2D(Size,Size))*.5;
        const FVector2D Half(.5/Zoom,.5/Zoom);
        const FVector2D Min = Center()-Half;
        Map.SetUVRegion(FBox2f(FVector2f(Min), FVector2f(Min+2.*Half)));
        FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Size,Size),
            FSlateLayoutTransform(FVector2f(Start))), &Map);
        for (const auto& Site : Sites)
        {
            const FVector2D At = (Site.Key - Min) * Zoom;
            const FVector2f P(Start + At * Size);
            if (At.GetMin()*Size < 6. || (1.-At.GetMax())*Size < 6.) continue;
            const TArray<FVector2f> Mark = Site.Value ?
                TArray<FVector2f>{P+FVector2f(0,-5),P+FVector2f(5,0),P+FVector2f(0,5),P-FVector2f(5,0),P-FVector2f(0,5)} :
                TArray<FVector2f>{P-FVector2f(0,5),P+FVector2f(5,4),P+FVector2f(-5,4),P-FVector2f(0,5)};
            FSlateDrawElement::MakeLines(Out, Layer+1, G.ToPaintGeometry(), Mark, ESlateDrawEffect::None,
                Site.Value ? FLinearColor(.25,1,.48) : FLinearColor(1,.3,.12), true, 2);
        }
        const FVector2D UV = (PlayerUV()-Min)*Zoom;
        if (UV.X<0 || UV.Y<0 || UV.X>1 || UV.Y>1) return Layer+1;
        const FVector2D P = Start + UV*Size;
        const double Yaw = FMath::DegreesToRadians(Player->GetControlRotation().Yaw);
        const FVector2D Forward(FMath::Cos(Yaw),FMath::Sin(Yaw)), Right(-Forward.Y,Forward.X);
        const TArray<FVector2f> Arrow = {FVector2f(P+Forward*12), FVector2f(P-Forward*8+Right*7),
            FVector2f(P-Forward*4), FVector2f(P-Forward*8-Right*7), FVector2f(P+Forward*12)};
        FSlateDrawElement::MakeLines(Out, Layer+1, G.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, FLinearColor::Black,true,5);
        FSlateDrawElement::MakeLines(Out, Layer+2, G.ToPaintGeometry(), Arrow, ESlateDrawEffect::None, FLinearColor(.35,1,.93),true,2);
        return Layer+2;
    }
private:
    static double Side(const FGeometry& G) { return FMath::Max(1.,double(G.GetLocalSize().GetMin())); }
    FVector2D PlayerUV() const
    {
        if (!Region.IsValid() || !Player.IsValid()) return FVector2D(.5,.5);
        const FVector Local = Player->GetActorLocation()-Region->GetActorLocation();
        return FVector2D(Local.X/Region->ExtentCm.X,Local.Y/Region->ExtentCm.Y);
    }
    FVector2D ClampCenter(FVector2D P) const
    {
        const double H = .5/Zoom;
        return FVector2D(FMath::Clamp(P.X,H,1.-H),FMath::Clamp(P.Y,H,1.-H));
    }
    FVector2D Center() const { return ClampCenter(Follow ? PlayerUV() : Pan); }
    TWeakObjectPtr<ASurvivalGroundCover> Region;
    TWeakObjectPtr<ASurvivalCharacter> Player;
    FSimpleDelegate Close;
    TArray<TPair<FVector2D, bool>> Sites;
    mutable FSlateBrush Map;
    FVector2D Last = FVector2D::ZeroVector, Pan = FVector2D(.5,.5);
    double Zoom = 1.;
    bool Follow = true;
};
}

void ASurvivalHUD::OpenRegionMap(ASurvivalCharacter& Player)
{
    auto* Local = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
    if (!Local || !Local->ViewportClient || MapRoot || MenuRoot) return;
    ASurvivalGroundCover* Region = nullptr;
    for (TActorIterator<ASurvivalGroundCover> It(GetWorld()); It; ++It)
        if (It->ExtentCm.GetMin() > 0) { Region = *It; break; }
    if (!Region || !RegionChart)
    {
        PlayerOwner->ClientMessage(TEXT("Crossroads map unavailable in this level."));
        return;
    }
    auto Map = SNew(SCrossroadsMap).Region(Region).Player(&Player).Texture(RegionChart)
        .OnClose(FSimpleDelegate::CreateUObject(this, &ASurvivalHUD::CloseRegionMap));
    MapPlayer = &Player;
    MapRoot = SNew(SBorder).Padding(18).BorderBackgroundColor(FLinearColor(.025,.035,.04,1))
        [SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("CROSSROADS   /   NORTH UP")))]
            + SVerticalBox::Slot().FillHeight(1)[Map]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("◇  Trader     △  Bandit post     |     Wheel  Zoom     Drag  Pan     Home  Follow player     M / Esc  Close")))]];
    Local->ViewportClient->AddViewportWidgetForPlayer(Local,MapRoot.ToSharedRef(),20);
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(Map);
    PlayerOwner->SetInputMode(Mode);
    PlayerOwner->bShowMouseCursor = true;
}

void ASurvivalHUD::CloseRegionMap()
{
    if (!MapRoot) return;
    if (PlayerOwner)
    {
        auto* Local = PlayerOwner->GetLocalPlayer();
        if (Local && Local->ViewportClient)
            Local->ViewportClient->RemoveViewportWidgetForPlayer(Local,MapRoot.ToSharedRef());
        PlayerOwner->SetInputMode(FInputModeGameOnly());
        PlayerOwner->bShowMouseCursor = false;
    }
    MapRoot.Reset();
    MapPlayer.Reset();
}
