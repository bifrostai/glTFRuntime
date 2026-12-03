#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/Object.h"
#include "glTFRuntimeTestsStaticMeshReceiver.generated.h"

/**
 * Receives the static mesh of an async glTFRuntime load in automation tests, whose callback is a dynamic delegate.
 * Records the collision state at the moment the mesh is handed over.
 */
UCLASS()
class UglTFRuntimeTestsStaticMeshReceiver : public UObject
{
	GENERATED_BODY()

public:

	UFUNCTION()
	void OnStaticMeshLoaded(UStaticMesh* InStaticMesh)
	{
		bLoaded = true;
		StaticMesh = InStaticMesh;
		if (StaticMesh && StaticMesh->GetBodySetup())
		{
			const UBodySetup* BodySetup = StaticMesh->GetBodySetup();
			NumTriMeshesWhenLoaded = BodySetup->TriMeshGeometries.Num();
			NumCookedHullsWhenLoaded = 0;
			for (const FKConvexElem& ConvexElem : BodySetup->AggGeom.ConvexElems)
			{
				if (ConvexElem.GetChaosConvexMesh().IsValid())
				{
					NumCookedHullsWhenLoaded++;
				}
			}
		}
	}

	UPROPERTY()
	TObjectPtr<UStaticMesh> StaticMesh;

	bool bLoaded = false;
	int32 NumTriMeshesWhenLoaded = -1;
	int32 NumCookedHullsWhenLoaded = -1;
};
