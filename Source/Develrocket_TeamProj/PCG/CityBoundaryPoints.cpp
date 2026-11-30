#include "PCG/CityBoundaryPoints.h"

#include "Data/PCGBasePointData.h"
#include "Data/PCGPointData.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Framework/TBLevelManager.h"
#include "Metadata/PCGMetadata.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"

class FCityBoundaryPointsElement : public IPCGElement
{
protected:
	virtual bool CanExecuteOnlyOnMainThread(FPCGContext*) const override { return true; }
	virtual bool IsCacheable(const UPCGSettings*) const override { return false; }
	virtual bool SupportsBasePointDataInputs(FPCGContext*) const override { return true; }

	virtual bool ExecuteInternal(FPCGContext* Context) const override
	{
		const UCityBoundaryPointsSettings* Settings = Context->GetInputSettings<UCityBoundaryPointsSettings>();
		const UStaticMesh* Mesh = Settings->BoundaryMesh.Get();
		const UPCGComponent* Component = Cast<UPCGComponent>(Context->ExecutionSource.GetObject());
		UWorld* World = Component ? Component->GetWorld() : nullptr;
		if (!Mesh || !World) return true;

		const FBox MeshBounds = Mesh->GetBoundingBox();
		const double MeshLength = MeshBounds.GetSize().X;
		if (MeshLength <= 1.0) return true;

		FBox SpawnBounds(ForceInit);
		for (TActorIterator<ATBLevelManager> It(World); It; ++It)
		{
			if (!It->HasSpawnArea()) continue;
			AActor* Floor = nullptr;
			int32 MaxAttempts = 0;
			float TraceHeight = 0.0f;
			if (!It->GetSpawnFloorSearchParameters(Floor, SpawnBounds, MaxAttempts, TraceHeight)) return true;
			break;
		}

		UPCGPointData* Points = FPCGContext::NewObject_AnyThread<UPCGPointData>(Context);
		auto* MeshAttribute = Points->Metadata->CreateAttribute<FSoftObjectPath>(
			TEXT("BoundaryMesh"), FSoftObjectPath(Mesh), false, false);
		for (const FPCGTaggedData& Tagged : Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
		{
			const UPCGBasePointData* Floors = Cast<UPCGBasePointData>(Tagged.Data);
			if (!Floors) continue;
			for (int32 Index = 0; Index < Floors->GetNumPoints(); ++Index)
			{
				const FBox Floor = FBox(Floors->GetBoundsMin(Index), Floors->GetBoundsMax(Index)).TransformBy(Floors->GetTransform(Index));
				const FVector FloorCenter = Floor.GetCenter();
				const double Fallback = FMath::Max(0.0, Settings->FallbackSpawnHalfExtent);
				const FBox Inner = SpawnBounds.IsValid ? SpawnBounds :
					FBox(FloorCenter - FVector(Fallback, Fallback, 0), FloorCenter + FVector(Fallback, Fallback, 0));
				const FVector2D HalfSize = FVector2D(Floor.GetExtent())
					- FVector2D(FMath::Max(Settings->FloorEdgeInset, MeshBounds.GetExtent().Y));
				if (HalfSize.X <= 1.0 || HalfSize.Y <= 1.0) continue;

				// 메시의 로컬 X축을 외곽 변에 맞추고 피벗에서 벽 중심까지의 거리 보정
				const FVector MeshBaseCenter(MeshBounds.GetCenter().X, MeshBounds.GetCenter().Y, MeshBounds.Min.Z);
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const bool bAlongX = Side < 2;
					const double Length = 2.0 * (bAlongX ? HalfSize.X : HalfSize.Y);
					const int32 Count = FMath::Clamp(FMath::CeilToInt(Length / MeshLength), 1, 1024);
					const double Step = Length / Count;
					const double Edge = (Side % 2 == 0 ? -1.0 : 1.0) * (bAlongX ? HalfSize.Y : HalfSize.X);
					const FQuat Rotation = FRotator(0.0, bAlongX ? 0.0 : 90.0, 0.0).Quaternion();
					const FVector Scale(Step / MeshLength, 1.0, 1.0);
					for (int32 Segment = 0; Segment < Count; ++Segment)
					{
						const double Along = -Length * 0.5 + (Segment + 0.5) * Step;
						const FVector Center(FloorCenter.X + (bAlongX ? Along : Edge), FloorCenter.Y + (bAlongX ? Edge : Along), Floor.Max.Z);
						const FTransform Transform(Rotation, Center - Rotation.RotateVector(Scale * MeshBaseCenter), Scale);
						if (MeshBounds.TransformBy(Transform).IntersectXY(Inner)) continue;

						FPCGPoint& Point = Points->GetMutablePoints().AddDefaulted_GetRef();
						Point.Transform = Transform;
						Point.BoundsMin = MeshBounds.Min;
						Point.BoundsMax = MeshBounds.Max;
						Point.Density = 1.0f;
						Point.Seed = static_cast<int32>(GetTypeHash(Center));
						Point.MetadataEntry = Points->Metadata->AddEntry();
						MeshAttribute->SetValue(Point.MetadataEntry, FSoftObjectPath(Mesh));
					}
				}
			}
		}

		FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
		Output.Pin = PCGPinConstants::DefaultOutputLabel;
		Output.Data = Points;
		return true;
	}
};

FPCGElementPtr UCityBoundaryPointsSettings::CreateElement() const
{
	return MakeShared<FCityBoundaryPointsElement>();
}
