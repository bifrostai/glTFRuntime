#if WITH_DEV_AUTOMATION_TESTS
#include "glTFRuntimeEditor.h"
#include "glTFRuntimeFunctionLibrary.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "glTFRuntimeTestsStaticMeshReceiver.h"

// CollisionProxies.gltf: "Body" (1 triangle), "COL_Body" (2 triangles) and "UCX_Body_00"
// (a 1m tetrahedron, 4 triangles) under "Proxies", which is translated 2m up.
namespace glTFRuntime::Tests::Collision
{
	UglTFRuntimeAsset* LoadFixture()
	{
		FFixturePath Fixture("CollisionProxies.gltf");
		return UglTFRuntimeFunctionLibrary::glTFLoadAssetFromFilename(Fixture.Path, false, FglTFRuntimeConfig());
	}

	FglTFRuntimeStaticMeshConfig MakeStaticMeshConfig(UObject* Outer, const FString& ConvexPrefix, const FString& ComplexPrefix)
	{
		FglTFRuntimeStaticMeshConfig StaticMeshConfig;
		StaticMeshConfig.CacheMode = EglTFRuntimeCacheMode::None;
		StaticMeshConfig.bBuildSimpleCollision = true;
		StaticMeshConfig.Outer = Outer;
		StaticMeshConfig.ConvexCollisionNodePrefix = ConvexPrefix;
		StaticMeshConfig.ComplexCollisionNodePrefix = ComplexPrefix;
		return StaticMeshConfig;
	}

	UStaticMesh* LoadCollisionProxies(UObject* Outer, const FString& ConvexPrefix, const FString& ComplexPrefix, UglTFRuntimeAsset*& OutAsset)
	{
		OutAsset = LoadFixture();
		return OutAsset->LoadStaticMeshRecursive("", {}, MakeStaticMeshConfig(Outer, ConvexPrefix, ComplexPrefix));
	}

	// Loads the fixture with the async recursive loader, then runs Checks on a later frame once the mesh has been
	// handed over. The receiver records the collision state at hand-over time. Destroys World (if any) afterwards.
	void LoadCollisionProxiesAsync(FAutomationTestBase& Test, UWorld* World, const FString& ConvexPrefix, const FString& ComplexPrefix,
		TFunction<void(UglTFRuntimeTestsStaticMeshReceiver& Receiver, UglTFRuntimeAsset& Asset)> Checks)
	{
		UglTFRuntimeTestsStaticMeshReceiver* Receiver = NewObject<UglTFRuntimeTestsStaticMeshReceiver>();
		Receiver->AddToRoot();
		UglTFRuntimeAsset* Asset = LoadFixture();
		Asset->AddToRoot();

		FglTFRuntimeStaticMeshAsync AsyncCallback;
		AsyncCallback.BindUFunction(Receiver, GET_FUNCTION_NAME_CHECKED(UglTFRuntimeTestsStaticMeshReceiver, OnStaticMeshLoaded));
		Asset->LoadStaticMeshRecursiveAsync("", {}, AsyncCallback, MakeStaticMeshConfig(World, ConvexPrefix, ComplexPrefix));
		Test.TestFalse("The mesh is not handed over synchronously", Receiver->bLoaded);

		const double StartSeconds = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([&Test, World, Receiver, Asset, StartSeconds, Checks]()
			{
				if (!Receiver->bLoaded && FPlatformTime::Seconds() - StartSeconds < 30.0)
				{
					return false;
				}

				if (Test.TestTrue("The mesh is handed over within 30 seconds", Receiver->StaticMesh != nullptr))
				{
					Checks(*Receiver, *Asset);
				}

				Receiver->RemoveFromRoot();
				Asset->RemoveFromRoot();
				if (World)
				{
					World->DestroyWorld(false);
				}
				return true;
			}));
	}

	int32 GetNumRenderTriangles(UStaticMesh* StaticMesh)
	{
		return StaticMesh->GetRenderData()->LODResources[0].GetNumTriangles();
	}

	// Bytes of proxy triangles still held by the body setup's collision data provider, -1 if the body setup has none
	int64 GetRetainedCollisionProxyBytes(UStaticMesh* StaticMesh)
	{
		UObject* Outer = StaticMesh->GetBodySetup()->GetOuter();
		if (!Outer || Outer->GetClass()->GetName() != TEXT("glTFRuntimeCollisionDataProvider"))
		{
			return -1;
		}
		return Outer->GetResourceSizeBytes(EResourceSizeMode::Exclusive);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_Proxies, "glTFRuntime.UnitTests.Collision.Proxies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_Proxies::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	UglTFRuntimeAsset* Asset = nullptr;
	UStaticMesh* StaticMesh = glTFRuntime::Tests::Collision::LoadCollisionProxies(World, "UCX_", "COL_", Asset);

	if (TestNotNull("StaticMesh", StaticMesh))
	{
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		TestEqual("Render triangles == 1", glTFRuntime::Tests::Collision::GetNumRenderTriangles(StaticMesh), 1);
		TestEqual("CollisionTraceFlag == CTF_UseDefault", static_cast<int32>(BodySetup->CollisionTraceFlag.GetValue()), static_cast<int32>(ECollisionTraceFlag::CTF_UseDefault));
		TestEqual("TriMeshGeometries.Num() == 1", BodySetup->TriMeshGeometries.Num(), 1);
		TestEqual("Proxy triangles released after cooking", glTFRuntime::Tests::Collision::GetRetainedCollisionProxyBytes(StaticMesh), static_cast<int64>(0));
		TestEqual("BoxElems.Num() == 0", BodySetup->AggGeom.BoxElems.Num(), 0);
		if (TestEqual("ConvexElems.Num() == 1", BodySetup->AggGeom.ConvexElems.Num(), 1))
		{
			const FKConvexElem& ConvexElem = BodySetup->AggGeom.ConvexElems[0];
			TestTrue("ConvexElems[0] is cooked", ConvexElem.GetChaosConvexMesh().IsValid());
			TestEqual("ConvexElems[0].ElemBox.Min.Z == 200", ConvexElem.ElemBox.Min.Z, 200.0, 0.01);
			TestEqual("ConvexElems[0].ElemBox.Max.Z == 300", ConvexElem.ElemBox.Max.Z, 300.0, 0.01);
		}
		TestEqual("Asset->GetErrors().Num() == 0", Asset->GetErrors().Num(), 0);
	}

	World->DestroyWorld(false);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_ComplexOnly, "glTFRuntime.UnitTests.Collision.ComplexOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_ComplexOnly::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	UglTFRuntimeAsset* Asset = nullptr;
	UStaticMesh* StaticMesh = glTFRuntime::Tests::Collision::LoadCollisionProxies(World, "", "COL_", Asset);

	if (TestNotNull("StaticMesh", StaticMesh))
	{
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		TestEqual("Render triangles == 5", glTFRuntime::Tests::Collision::GetNumRenderTriangles(StaticMesh), 5);
		TestEqual("CollisionTraceFlag == CTF_UseComplexAsSimple", static_cast<int32>(BodySetup->CollisionTraceFlag.GetValue()), static_cast<int32>(ECollisionTraceFlag::CTF_UseComplexAsSimple));
		TestEqual("TriMeshGeometries.Num() == 1", BodySetup->TriMeshGeometries.Num(), 1);
		TestEqual("Proxy triangles released after cooking", glTFRuntime::Tests::Collision::GetRetainedCollisionProxyBytes(StaticMesh), static_cast<int64>(0));
		TestEqual("ConvexElems.Num() == 0", BodySetup->AggGeom.ConvexElems.Num(), 0);
		TestEqual("BoxElems.Num() == 0", BodySetup->AggGeom.BoxElems.Num(), 0);
	}

	World->DestroyWorld(false);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_ConvexOnly, "glTFRuntime.UnitTests.Collision.ConvexOnly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_ConvexOnly::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	UglTFRuntimeAsset* Asset = nullptr;
	UStaticMesh* StaticMesh = glTFRuntime::Tests::Collision::LoadCollisionProxies(World, "UCX_", "", Asset);

	if (TestNotNull("StaticMesh", StaticMesh))
	{
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		TestEqual("Render triangles == 3", glTFRuntime::Tests::Collision::GetNumRenderTriangles(StaticMesh), 3);
		TestEqual("CollisionTraceFlag == CTF_UseSimpleAsComplex", static_cast<int32>(BodySetup->CollisionTraceFlag.GetValue()), static_cast<int32>(ECollisionTraceFlag::CTF_UseSimpleAsComplex));
		TestEqual("TriMeshGeometries.Num() == 0", BodySetup->TriMeshGeometries.Num(), 0);
		TestEqual("ConvexElems.Num() == 1", BodySetup->AggGeom.ConvexElems.Num(), 1);
		TestEqual("BoxElems.Num() == 0", BodySetup->AggGeom.BoxElems.Num(), 0);
	}

	World->DestroyWorld(false);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_NoGameWorld, "glTFRuntime.UnitTests.Collision.NoGameWorld", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_NoGameWorld::RunTest(const FString& Parameters)
{
	UglTFRuntimeAsset* Asset = nullptr;
	UStaticMesh* StaticMesh = glTFRuntime::Tests::Collision::LoadCollisionProxies(nullptr, "UCX_", "COL_", Asset);

	if (TestNotNull("StaticMesh", StaticMesh))
	{
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		TestEqual("Render triangles == 1", glTFRuntime::Tests::Collision::GetNumRenderTriangles(StaticMesh), 1);
		TestEqual("TriMeshGeometries.Num() == 0", BodySetup->TriMeshGeometries.Num(), 0);
		TestEqual("ConvexElems.Num() == 0", BodySetup->AggGeom.ConvexElems.Num(), 0);
		TestEqual("BoxElems.Num() == 1", BodySetup->AggGeom.BoxElems.Num(), 1);
		TestEqual("Asset->GetErrors() == { proxies need a game world }", Asset->GetErrors(), { "FinalizeStaticMesh: Unable to build collision from proxy nodes without a valid StaticMesh Outer in a game world, using the configured collision instead" });
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_NoPrefixes, "glTFRuntime.UnitTests.Collision.NoPrefixes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_NoPrefixes::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	UglTFRuntimeAsset* Asset = nullptr;
	UStaticMesh* StaticMesh = glTFRuntime::Tests::Collision::LoadCollisionProxies(World, "", "", Asset);

	if (TestNotNull("StaticMesh", StaticMesh))
	{
		UBodySetup* BodySetup = StaticMesh->GetBodySetup();
		TestEqual("Render triangles == 7", glTFRuntime::Tests::Collision::GetNumRenderTriangles(StaticMesh), 7);
		TestEqual("TriMeshGeometries.Num() == 0", BodySetup->TriMeshGeometries.Num(), 0);
		TestEqual("ConvexElems.Num() == 0", BodySetup->AggGeom.ConvexElems.Num(), 0);
		TestEqual("BoxElems.Num() == 1", BodySetup->AggGeom.BoxElems.Num(), 1);
	}

	World->DestroyWorld(false);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_AsyncProxies, "glTFRuntime.UnitTests.Collision.AsyncProxies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_AsyncProxies::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	glTFRuntime::Tests::Collision::LoadCollisionProxiesAsync(*this, World, "UCX_", "COL_", [this](UglTFRuntimeTestsStaticMeshReceiver& Receiver, UglTFRuntimeAsset& Asset)
		{
			UBodySetup* BodySetup = Receiver.StaticMesh->GetBodySetup();
			TestEqual("Render triangles == 1", glTFRuntime::Tests::Collision::GetNumRenderTriangles(Receiver.StaticMesh), 1);
			TestEqual("TriMeshGeometries.Num() == 1 when handed over", Receiver.NumTriMeshesWhenLoaded, 1);
			TestEqual("Cooked hulls == 1 when handed over", Receiver.NumCookedHullsWhenLoaded, 1);
			TestEqual("Proxy triangles released after cooking", glTFRuntime::Tests::Collision::GetRetainedCollisionProxyBytes(Receiver.StaticMesh), static_cast<int64>(0));
			TestEqual("CollisionTraceFlag == CTF_UseDefault", static_cast<int32>(BodySetup->CollisionTraceFlag.GetValue()), static_cast<int32>(ECollisionTraceFlag::CTF_UseDefault));
			TestEqual("BoxElems.Num() == 0", BodySetup->AggGeom.BoxElems.Num(), 0);
			TestEqual("Asset.GetErrors().Num() == 0", Asset.GetErrors().Num(), 0);
		});

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_AsyncNoGameWorld, "glTFRuntime.UnitTests.Collision.AsyncNoGameWorld", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_AsyncNoGameWorld::RunTest(const FString& Parameters)
{
	glTFRuntime::Tests::Collision::LoadCollisionProxiesAsync(*this, nullptr, "UCX_", "COL_", [this](UglTFRuntimeTestsStaticMeshReceiver& Receiver, UglTFRuntimeAsset& Asset)
		{
			UBodySetup* BodySetup = Receiver.StaticMesh->GetBodySetup();
			TestEqual("Render triangles == 1", glTFRuntime::Tests::Collision::GetNumRenderTriangles(Receiver.StaticMesh), 1);
			TestEqual("TriMeshGeometries.Num() == 0", BodySetup->TriMeshGeometries.Num(), 0);
			TestEqual("ConvexElems.Num() == 0", BodySetup->AggGeom.ConvexElems.Num(), 0);
			TestEqual("BoxElems.Num() == 1", BodySetup->AggGeom.BoxElems.Num(), 1);
			TestEqual("Asset.GetErrors() == { proxies need a game world }", Asset.GetErrors(), { "FinalizeStaticMesh: Unable to build collision from proxy nodes without a valid StaticMesh Outer in a game world, using the configured collision instead" });
		});

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FglTFRuntimeTests_Collision_AsyncNoPrefixes, "glTFRuntime.UnitTests.Collision.AsyncNoPrefixes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FglTFRuntimeTests_Collision_AsyncNoPrefixes::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

	glTFRuntime::Tests::Collision::LoadCollisionProxiesAsync(*this, World, "", "", [this](UglTFRuntimeTestsStaticMeshReceiver& Receiver, UglTFRuntimeAsset& Asset)
		{
			UBodySetup* BodySetup = Receiver.StaticMesh->GetBodySetup();
			TestEqual("Render triangles == 7", glTFRuntime::Tests::Collision::GetNumRenderTriangles(Receiver.StaticMesh), 7);
			TestEqual("TriMeshGeometries.Num() == 0", BodySetup->TriMeshGeometries.Num(), 0);
			TestEqual("BoxElems.Num() == 1", BodySetup->AggGeom.BoxElems.Num(), 1);
		});

	return true;
}

#endif
