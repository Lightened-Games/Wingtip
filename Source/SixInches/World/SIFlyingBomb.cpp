// Six Inches - flying bomb actor.

#include "World/SIFlyingBomb.h"
#include "World/SIAirspaceSubsystem.h"
#include "Audio/SISynth.h"
#include "Feedback/SIPuffActor.h"
#include "Feedback/SICameraShakes.h"
#include "SixInches.h"
#include "Components/StaticMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/AudioComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

ASIFlyingBomb::ASIFlyingBomb()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Tags.Add(TEXT("SI.Bomb"));

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	RootComponent = Body;

	Chevron = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chevron"));
	Chevron->SetupAttachment(Body);
	Chevron->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chevron->SetUsingAbsoluteRotation(true);
	Chevron->CastShadow = false;
	Chevron->ComponentTags.Add(TEXT("NoCollide"));

	Flame = CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Body);
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->CastShadow = false;

	Autopilot = CreateDefaultSubobject<USITippableComponent>(TEXT("Autopilot"));

	BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/SixInches/Meshes/SM_FlyingBomb.SM_FlyingBomb")));
	ChevronMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/SixInches/Meshes/SM_Chevron.SM_Chevron")));
	ChevronMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/SixInches/Materials/MI_SI_MarkerAccent.MI_SI_MarkerAccent")));
	FlameMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/SixInches/Materials/MI_SI_Dot.MI_SI_Dot")));
}

void ASIFlyingBomb::BeginPlay()
{
	if (UStaticMesh* M = BodyMesh.LoadSynchronous())
	{
		Body->SetStaticMesh(M);
		if (const UStaticMeshSocket* S = M->FindSocket(TEXT("TipL"))) { TipLeftLocal = S->RelativeLocation; }
		if (const UStaticMeshSocket* S = M->FindSocket(TEXT("TipR"))) { TipRightLocal = S->RelativeLocation; }
		if (const UStaticMeshSocket* S = M->FindSocket(TEXT("Jet"))) { JetLocal = S->RelativeLocation; }
	}
	if (UStaticMesh* M = ChevronMesh.LoadSynchronous())
	{
		Chevron->SetStaticMesh(M);
		if (UMaterialInterface* Mat = ChevronMaterial.LoadSynchronous())
		{
			Chevron->SetMaterial(0, Mat);
		}
	}
	if (UMaterialInterface* Mat = FlameMaterial.LoadSynchronous())
	{
		FlameMID = UMaterialInstanceDynamic::Create(Mat, this);
		FlameMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.55f, 0.22f));
		FlameMID->SetScalarParameterValue(TEXT("Glow"), FlameGlow);
		FlameMID->SetScalarParameterValue(TEXT("Opacity"), 1.0f);
		Flame->AddElement(FlameMID, nullptr, false, FlameSize * 1.2f, FlameSize * 1.2f, nullptr);
	}
	Flame->SetRelativeLocation(JetLocal + FVector(25.0f, 0.0f, 0.0f)); // inside the tailpipe: behind it, it read as a shaded ball capping the pipe (user 2026-11-17)
	Super::BeginPlay();

	USILoopSynth* S = nullptr;
	JetAudio = USIAudioLibrary::CreateLoop(this, Body, ESILoopKind::PulseJet, 100 + static_cast<int32>(GetUniqueID() % 1000), true, JetFalloff, S);
	JetSynth = S;
	if (JetSynth)
	{
		JetSynth->SetLoopVolume(JetVolume);
		JetSynth->SetDrive(0.5f);
	}
	Autopilot->OnImpact.AddDynamic(this, &ASIFlyingBomb::HandleImpact);
	Autopilot->OnStateChanged.AddDynamic(this, &ASIFlyingBomb::HandleState);
	if (USIAirspaceSubsystem* Air = GetWorld()->GetSubsystem<USIAirspaceSubsystem>())
	{
		Air->RegisterBomb(this);
	}
}

void ASIFlyingBomb::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* W = GetWorld())
	{
		if (USIAirspaceSubsystem* Air = W->GetSubsystem<USIAirspaceSubsystem>())
		{
			Air->UnregisterBomb(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

FSIWingFrame ASIFlyingBomb::GetWingFrame() const
{
	FSIWingFrame W;
	const FTransform T = GetActorTransform();
	W.Location = T.GetLocation();
	W.Forward = Autopilot ? FRotator(Autopilot->GetFlightRotation().Pitch, Autopilot->GetFlightRotation().Yaw, 0.0f).Vector() : GetActorForwardVector();
	W.Right = GetActorRightVector();
	W.Up = GetActorUpVector();
	W.TipLeft = T.TransformPosition(TipLeftLocal);
	W.TipRight = T.TransformPosition(TipRightLocal);
	W.Speed = Autopilot ? Autopilot->GetSpeed() : 0.0f;
	return W;
}

bool ASIFlyingBomb::IsTippable() const
{
	return Autopilot && Autopilot->GetState() == ESIAutopilotState::Cruise;
}

void ASIFlyingBomb::SetLiftProgress(float Progress01, float LiftedSide)
{
	if (Autopilot) { Autopilot->SetLiftProgress(Progress01, LiftedSide); }
}

void ASIFlyingBomb::Tip(float LiftedSide)
{
	if (Autopilot) { Autopilot->Tip(LiftedSide); }
}

FVector ASIFlyingBomb::PredictTipImpact(float LiftedSide) const
{
	return Autopilot ? Autopilot->PredictTipImpact(LiftedSide) : GetActorLocation();
}

void ASIFlyingBomb::Bump(const FVector& Velocity)
{
	if (Autopilot) { Autopilot->Bump(Velocity); }
}

void ASIFlyingBomb::HandleState(ESIAutopilotState NewState)
{
	if (NewState == ESIAutopilotState::Tipped || NewState == ESIAutopilotState::TownDive)
	{
		// The famous silence: the jet sputters a moment longer, then cuts.
		EngineCutTimer = NewState == ESIAutopilotState::Tipped ? 0.6f : 0.2f;
		Chevron->SetVisibility(false);
	}
}

void ASIFlyingBomb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FlickerTime += DeltaSeconds;
	if (EngineCutTimer > 0.0f)
	{
		EngineCutTimer -= DeltaSeconds;
		if (EngineCutTimer <= 0.0f)
		{
			if (JetAudio) { JetAudio->FadeOut(0.25f, 0.0f); }
			Flame->SetVisibility(false);
		}
	}
	// A small hot core in the nozzle. The flicker runs every frame through the material (cheap) instead of resizing the
	// billboard, which rebuilt its render proxy and so only stepped 20 times a second (user 2026-11-17: "these jets are lagging").
	if (FlameMID && Flame->IsVisible())
	{
		const float Pulse = FMath::Abs(FMath::Sin(FlickerTime * 47.0f * UE_PI));
		const float F = FMath::Clamp(0.55f + 0.35f * Pulse + 0.2f * FMath::PerlinNoise1D(FlickerTime * 9.0f), 0.3f, 1.0f);
		FlameMID->SetScalarParameterValue(TEXT("Opacity"), F);
		FlameMID->SetScalarParameterValue(TEXT("Glow"), FlameGlow * (0.7f + 0.5f * F));
	}

	// World marker: an amber chevron above the bomb, scaled so it stays readable from far away.
	if (Chevron->IsVisible() || (Autopilot && Autopilot->GetState() == ESIAutopilotState::Cruise))
	{
		const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const float Dist = Cam ? FVector::Dist(Cam->GetCameraLocation(), GetActorLocation()) : 100000.0f;
		const bool bShow = Dist > ChevronHideDistance && Autopilot && Autopilot->GetState() == ESIAutopilotState::Cruise;
		Chevron->SetVisibility(bShow);
		if (bShow)
		{
			const float Scale = FMath::Clamp(Dist / 100000.0f * ChevronScalePerKm, 0.6f, 9.0f);
			const FVector CamLoc = Cam ? Cam->GetCameraLocation() : GetActorLocation();
			const float Yaw = (CamLoc - GetActorLocation()).Rotation().Yaw;
			Chevron->SetWorldLocationAndRotation(GetActorLocation() + FVector(0.0f, 0.0f, ChevronHeight * FMath::Max(1.0f, Scale * 0.6f)), FRotator(0.0f, Yaw, 0.0f));
			Chevron->SetWorldScale3D(FVector(Scale));
		}
	}
}

void ASIFlyingBomb::HandleImpact(FVector Location, bool bTipped)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Reviewer 2026-11-18: "the blast is a flat orange ball in the air" and "white haze from 1:08" (six 165 m grey columns
	// rose to our height). Now: a short flash of several small sprites, a rolling fireball that darkens as it climbs,
	// sparks and dirt thrown out, fire burning on the ground, and dark smoke that stays low (well under the fighters).
	const int32 Seed = Autopilot ? Autopilot->Index * 31 : 7;
	FSIPuffSpec Flash;
	Flash.Material = ESIPuffMaterial::Glow;
	Flash.Count = 5;
	Flash.Spread = 450.0f;
	Flash.Life = 0.22f;
	Flash.SizeStart = 800.0f;
	Flash.SizeEnd = 2400.0f;
	Flash.Color = FLinearColor(1.0f, 0.82f, 0.55f);
	Flash.Glow = 3.4f;
	ASIPuffActor::Spawn(World, Flash, Location + FVector(0.0f, 0.0f, 250.0f), Seed + 1);

	for (int32 i = 0; i < 3; ++i)
	{
		FSIPuffSpec Fireball;
		Fireball.Material = ESIPuffMaterial::Glow;
		Fireball.Count = 4;
		Fireball.Spread = 500.0f + 150.0f * i;
		Fireball.Delay = 0.05f * i;
		Fireball.Life = 0.9f + 0.25f * i;
		Fireball.SizeStart = 1000.0f;
		Fireball.SizeEnd = 3000.0f + 500.0f * i;
		Fireball.Color = FLinearColor(1.0f, 0.42f - 0.08f * i, 0.1f);
		Fireball.Glow = 2.6f - 0.5f * i;
		Fireball.Rise = 500.0f;
		Fireball.Velocity = FVector(0.0f, 0.0f, 900.0f);
		ASIPuffActor::Spawn(World, Fireball, Location + FVector(0.0f, 0.0f, 300.0f + 200.0f * i), Seed + 2 + i);
	}

	FSIPuffSpec Sparks;
	Sparks.Material = ESIPuffMaterial::Glow;
	Sparks.bSoftDot = true;
	Sparks.Count = 14;
	Sparks.Spread = 1400.0f;
	Sparks.Life = 1.4f;
	Sparks.SizeStart = 90.0f;
	Sparks.SizeEnd = 30.0f;
	Sparks.Color = FLinearColor(1.0f, 0.7f, 0.3f);
	Sparks.Glow = 3.0f;
	Sparks.Velocity = FVector(0.0f, 0.0f, 1800.0f);
	Sparks.Drag = 1.2f;
	ASIPuffActor::Spawn(World, Sparks, Location + FVector(0.0f, 0.0f, 300.0f), Seed + 6);

	FSIPuffSpec Dirt;
	Dirt.Count = 7;
	Dirt.Spread = 1100.0f;
	Dirt.Life = 3.0f;
	Dirt.SizeStart = 900.0f;
	Dirt.SizeEnd = 2600.0f;
	Dirt.Color = FLinearColor(0.13f, 0.1f, 0.07f);
	Dirt.Opacity = 0.9f;
	Dirt.Rise = 250.0f;
	ASIPuffActor::Spawn(World, Dirt, Location + FVector(0.0f, 0.0f, 400.0f), Seed + 7);

	// Fire left burning in the crater.
	FSIPuffSpec Fire;
	Fire.Material = ESIPuffMaterial::Glow;
	Fire.Count = 5;
	Fire.Spread = 420.0f;
	Fire.Delay = 0.4f;
	Fire.Life = 6.5f;
	Fire.SizeStart = 1000.0f;
	Fire.SizeEnd = 1300.0f;
	Fire.Color = FLinearColor(1.0f, 0.38f, 0.08f);
	Fire.Glow = 2.2f;
	Fire.Rise = 40.0f;
	ASIPuffActor::Spawn(World, Fire, Location + FVector(0.0f, 0.0f, 200.0f), Seed + 8);

	// Dark smoke rolling up from the fire: staggered, kept low (tops out around 60-90 m).
	for (int32 i = 0; i < 5; ++i)
	{
		FSIPuffSpec Col;
		Col.Count = 3;
		Col.Spread = 500.0f + 120.0f * i;
		Col.Delay = 0.5f + i * 0.8f;
		Col.Life = 9.0f;
		Col.SizeStart = 1600.0f + i * 200.0f;
		Col.SizeEnd = 4600.0f + i * 500.0f;
		Col.Color = FLinearColor(0.045f, 0.042f, 0.04f);
		Col.Opacity = 0.85f - i * 0.08f;
		Col.Rise = 380.0f + i * 60.0f;
		Col.Velocity = FVector(0.0f, 0.0f, 300.0f);
		ASIPuffActor::Spawn(World, Col, Location + FVector(0.0f, 0.0f, 600.0f + i * 500.0f), Seed + 10 + i);
	}
	if (USIAirspaceSubsystem* Air = World->GetSubsystem<USIAirspaceSubsystem>())
	{
		Air->AddTurbulence(Location, TurbulenceRadius, TurbulenceHeight, TurbulenceLife, 1.0f);
		Air->UnregisterBomb(this);
	}

	// The boom reaches the listener at the speed of sound.
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const float Dist = Cam ? FVector::Dist(Cam->GetCameraLocation(), Location) / SI_CM : 0.0f;
	const float Delay = FMath::Clamp(Dist / FMath::Max(SoundSpeed, 1.0f), 0.0f, 6.0f);
	const FVector At = Location;
	FTimerHandle Handle;
	TWeakObjectPtr<UWorld> WeakWorld(World);
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, At]()
	{
		if (WeakWorld.IsValid())
		{
			USIAudioLibrary::PlaySynthAtLocation(WeakWorld.Get(), USIAudioLibrary::Explosion(), At, 1.0f, 1.0f, 9000.0f);
		}
	}), FMath::Max(Delay, 0.01f), false);
	UGameplayStatics::PlayWorldCameraShake(this, USIShakeExplosion::StaticClass(), Location, ShakeInnerRadius, ShakeOuterRadius, 1.0f);

	UE_LOG(LogSixInches, Display, TEXT("[SixInches] Bomb %d impact at %s (tipped %d)"), Autopilot->Index, *Location.ToString(), bTipped ? 1 : 0);
	SetActorHiddenInGame(true);
	if (JetAudio) { JetAudio->Stop(); }
	SetLifeSpan(0.5f);
}
