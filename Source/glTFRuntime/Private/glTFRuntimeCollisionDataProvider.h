#pragma once

#include "CoreMinimal.h"
#include "Interface_CollisionDataProviderCore.h"
#include "Interfaces/Interface_CollisionDataProvider.h"
#include "UObject/Object.h"
#include "glTFRuntimeCollisionDataProvider.generated.h"

/**
 * Supplies the triangles of collision proxy nodes to a static mesh's body setup.
 *
 * A body setup cooks its triangle collision from its outer, which for a static mesh
 * is the render data. Outering the body setup to this object instead cooks it from
 * the proxy triangles, which never become render data.
 */
UCLASS()
class UglTFRuntimeCollisionDataProvider : public UObject, public IInterface_CollisionDataProvider
{
	GENERATED_BODY()

public:

	void SetTriangles(const TArray<FVector>& InVertices, const TArray<uint32>& InIndices);

	// Frees the triangles once cooked: the cooked collision keeps its own copy. The body setup can not be cooked again afterwards.
	void ReleaseTriangles();

	virtual bool GetPhysicsTriMeshData(FTriMeshCollisionData* CollisionData, bool InUseAllTriData) override;
	virtual bool ContainsPhysicsTriMeshData(bool InUseAllTriData) const override;

	virtual void GetResourceSizeEx(FResourceSizeEx& CumulativeResourceSize) override;

private:

	TArray<FVector3f> Vertices;
	TArray<FTriIndices> Indices;
	bool bTrianglesReleased = false;
};
