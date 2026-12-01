// Six Inches - game mode: owns the match and the wave, wires the plane's components to them, and handles
// -autoplay plus the QA switches (-SIShots=, -SIEventShots, -SIExit, -SIRuns=, -SIDefeat=, -SIDumpAudio=, -SISeed=).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Data/SITypes.h"
#include "SIGameMode.generated.h"

class USIMatchComponent;
class USIWaveDirectorComponent;
class USIMatchConfig;

UCLASS()
class SIXINCHES_API ASIGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASIGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Match")
	TObjectPtr<USIMatchComponent> Match;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Match")
	TObjectPtr<USIWaveDirectorComponent> Wave;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	TSoftObjectPtr<USIMatchConfig> Config;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Autoplay")
	bool bAutoplayActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float KillZ = -2000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float StartSpeed = 160.0f;

	/** Each bomb stopped makes the air rougher: escalation = 1 + this x stopped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float EscalationPerStop = 0.12f; // was 0.35: by the last bombs the air was ~4x rougher and the end read as stutter (user 2026-11-17)
	/** Ceiling on the escalation multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float MaxEscalation = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float AutoplayRestartDelay = 6.0f; // 1.6 s hold + the report

	/** Hunters join from behind this much faster than the player (m/s), so they fly past in view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	float WingmanJoinOvertake = 45.0f;

	/** Squadron share (review 2026-11-18, user picked "split count + fewer kills"): hunters join this much later and hold
	 *  a bomb this much longer before it tips, so more of the wave is the player's. Provisional (C8). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Squadron")
	float SquadronJoinDelayScale = 1.0f; // 1.6 and 1.25 tried 2026-11-18: autoplay DEFEAT (far-lane bombs reached town)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Squadron")
	float SquadronHoldScale = 1.0f; // 1.5 and 1.25 tried with the above

	/** Epic scalability on launch (-1 keeps the user's settings). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning")
	int32 ScalabilityLevel = 3;

	UFUNCTION(BlueprintCallable, Category = "Match")
	void RequestRestart();

	bool IsAutoplay() const { return bAutoplayActive; }
	FString GetForcedDefeat() const { return ForcedDefeat; }

private:
	void CheckCommandLineAutoplay();
	void SetupAutoplayController();
	void ScheduleQAScreenshots();
	void EventShot(const TCHAR* Tag);
	void WirePawn(APawn* Pawn);
	void SetPlaneActive(bool bActive, bool bEnded);
	void WriteTelemetry(bool bVictory) const;

	UFUNCTION() void HandleState(ESIMatchState NewState, ESIMatchState OldState);
	UFUNCTION() void HandleCountdown(int32 SecondsLeft);
	UFUNCTION() void HandleBombLanded(const FSIBombResult& Result);
	UFUNCTION() void HandleMatchEnded(bool bVictory, ESIDefeatReason Reason, const FText& ReasonText);
	/** End screen: freeze the planes, bombs, smoke and guns where they are (user 2026-11-17: "pause the plane and everything on winning screen"). */
	void FreezeWorldForEnding();
	UPROPERTY(EditAnywhere, Category = "Tuning")
	bool bFreezeOnEnd = true;
	/** Seconds the play view and HUD hold after the round ends (the final count shows) before the ending camera and report. */
	UPROPERTY(EditAnywhere, Category = "Tuning")
	float EndHoldSeconds = 1.6f;
	/** Height-fog density set at start (the level's 0.004 read as a white wash late in the round). */
	UPROPERTY(EditAnywhere, Category = "Tuning")
	float FogDensity = 0.0028f;

	// Sunset (reviewer 2026-11-19: "make it in the evening at sunset"). Applied to the level's sun, sky and fog at start.
	// Provisional (C8): listed in Docs/TUNING.md. Exposure stays locked by the level's PPV.
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	bool bSunset = true;
	/** Sun elevation in degrees above the horizon. */
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset", meta = (ClampMin = "1", ClampMax = "40"))
	float SunElevation = 9.0f;
	/** Where the sun sits, degrees from the flight direction (+X); negative is left of the nose. */
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	float SunAzimuth = -62.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	float SunLux = 5200.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	float SunTemperature = 3400.0f;
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	float SkyLightIntensity = 1.6f;
	/** Haze colour (luminance, cd/m2): warm rose so the distance fades into the evening sky. */
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	FLinearColor SunsetFogInscatter = FLinearColor(46.0f, 32.0f, 31.0f);
	/** Glow around the sun in the haze (kept low: in 2026-11-18 a strong value washed the frame white). */
	UPROPERTY(EditAnywhere, Category = "Tuning|Sunset")
	FLinearColor SunsetSunInscatter = FLinearColor(14.0f, 7.0f, 2.5f);
	void ApplySunset();
	FTimerHandle EndHoldTimer;
	bool bEndVictory = false;
	UFUNCTION() void HandleDepleted(ESIDamageSource Source);
	UFUNCTION() void HandleCrashed(ESIDamageSource Source);
	UFUNCTION() void HandleSlot(bool bInSlot, AActor* Target);
	UFUNCTION() void HandlePreview(FSIGroundClass Predicted);
	UFUNCTION() void HandleTipped(AActor* Bomb, FSIGroundClass Predicted);
	UFUNCTION() void HandleDamaged(float Amount, ESIDamageSource Source, float HealthAfter);
	UFUNCTION() void HandleBand(bool bInBand);
	/** FactoryKit hands over after the start screen and intro: start the 3-2-1 countdown. */
	UFUNCTION() void HandleFlowStart();
	UFUNCTION() void HandleWingmanTipped(FName Callsign, AActor* Bomb, FSIGroundClass Predicted);
	class ASIWingman* SpawnWingman(const FSIWingmanSpec& Spec, const FVector& Location, const FRotator& Rotation, float SpeedMS);

	void LosePlane(ESIDamageSource Source);
	void AutoplayRunOver();

	UPROPERTY() TObjectPtr<USIMatchConfig> LoadedConfig;
	TWeakObjectPtr<APawn> WiredPawn;
	FString ForcedDefeat;
	FString ShotTag;
	bool bEventShots = false;
	float LastEventShot = -10.0f;
	int32 EventShotCount = 0;
	bool bPlaneLost = false;
	bool bFlowBegun = false;
	bool bPerfLog = false;
	double PerfLast = 0.0;
	double PerfWindowStart = 0.0;
	int32 PerfFrames = 0;
	int32 PerfOver33 = 0;
	float PerfSum = 0.0f;
	float PerfMax = 0.0f;
	bool bCountdownStarted = false;
	FTimerHandle AutoplayEndTimer;
};
