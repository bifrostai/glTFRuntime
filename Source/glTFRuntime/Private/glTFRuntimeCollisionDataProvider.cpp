#include "glTFRuntimeCollisionDataProvider.h"

#include "glTFRuntimeParser.h"

void UglTFRuntimeCollisionDataProvider::SetTriangles(const TArray<FVector>& InVertices, const TArray<uint32>& InIndices)
{
	Vertices.Reset(InVertices.Num());
	for (const FVector& Vertex : InVertices)
	{
		Vertices.Add(FVector3f(Vertex));
	}

	Indices.Reset(InIndices.Num() / 3);
	for (int32 Index = 0; Index + 2 < InIndices.Num(); Index += 3)
	{
		FTriIndices& Triangle = Indices.AddDefaulted_GetRef();
		Triangle.v0 = InIndices[Index];
		Triangle.v1 = InIndices[Index + 1];
		Triangle.v2 = InIndices[Index + 2];
	}
	bTrianglesReleased = false;
}

void UglTFRuntimeCollisionDataProvider::ReleaseTriangles()
{
	Vertices.Empty();
	Indices.Empty();
	bTrianglesReleased = true;
}

bool UglTFRuntimeCollisionDataProvider::GetPhysicsTriMeshData(FTriMeshCollisionData* CollisionData, bool InUseAllTriData)
{
	if (!ContainsPhysicsTriMeshData(InUseAllTriData))
	{
		return false;
	}

	CollisionData->Vertices = Vertices;
	CollisionData->Indices = Indices;
	// one material per triangle, all mapped to the first section
	CollisionData->MaterialIndices.SetNumZeroed(Indices.Num());
	// same winding convention as UStaticMesh::GetPhysicsTriMeshData, so the proxy faces the same way as the render mesh
	CollisionData->bFlipNormals = true;

	return true;
}

bool UglTFRuntimeCollisionDataProvider::ContainsPhysicsTriMeshData(bool InUseAllTriData) const
{
	if (bTrianglesReleased)
	{
		// a second cook (after InvalidatePhysicsData) would silently leave the mesh without triangle collision
		UE_LOG(LogGLTFRuntime, Warning, TEXT("Collision proxy triangles of %s were released after cooking and can not be cooked again"), *GetPathNameSafe(GetOuter()));
	}
	return Vertices.Num() > 0 && Indices.Num() > 0;
}

void UglTFRuntimeCollisionDataProvider::GetResourceSizeEx(FResourceSizeEx& CumulativeResourceSize)
{
	Super::GetResourceSizeEx(CumulativeResourceSize);
	CumulativeResourceSize.AddDedicatedSystemMemoryBytes(Vertices.GetAllocatedSize() + Indices.GetAllocatedSize());
}
