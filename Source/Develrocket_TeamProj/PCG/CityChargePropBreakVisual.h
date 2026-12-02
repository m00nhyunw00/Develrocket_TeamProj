#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CityChargePropBreakVisual.generated.h"

class UNiagaraSystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(NotBlueprintable)
class ACityChargePropBreakVisual : public AActor
{
    GENERATED_BODY()

public:
    ACityChargePropBreakVisual();
    void Play(UStaticMesh& Mesh, const FVector& Direction, bool bInStreetlight);
    void PlayCapturePoint(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes, const UStaticMesh* StationaryMesh);
    virtual void Tick(float DeltaSeconds) override;

private:
    void PlayFragments(UStaticMesh& Mesh, const TArray<TObjectPtr<UStaticMesh>>& Meshes,
        const FVector& Direction, bool bStreetlight, bool bCapturePoint, const UStaticMesh* StationaryMesh = nullptr);

    struct FFragmentMotion
    {
        UStaticMeshComponent* Component = nullptr;
        FBox Bounds;
        FVector StartPivot;
        FVector Displacement;
        FVector SpinAxis;
        double SpinRadians = 0.0;
        double Lift = 0.0;
        double GroundHeight = 0.0;
        float Duration = 0.f;
        bool bFallsWithoutGround = false;
    };

    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> BollardFragments;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> StreetlightFragments;
    UPROPERTY() TObjectPtr<UNiagaraSystem> Dust;
    UPROPERTY() TObjectPtr<UNiagaraSystem> Sparks;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> StreetlightBreakSounds;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> BollardBreakSounds;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> CapturePointBreakSounds;

    TArray<FFragmentMotion> Fragments;
    FTransform InitialTransform;
    float Age = 0.f;
    float MotionDuration = 0.f;
};
