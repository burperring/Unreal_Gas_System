// 전투 판정 회귀 테스트
// 실행: UnrealEditor-Cmd.exe GASPrj.uproject /Game/GP/Level/GASMap -game -nullrhi -unattended
//       -UseFixedTimeStep -FPS=60 -ExecCmds="Automation RunTests GASPrj.Combat;Quit"
// 에디터에서는 Session Frontend > Automation 의 GASPrj.Combat 항목으로 실행할 수 있다.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AbilitySystem/GP_AttributeSet.h"
#include "AbilitySystem/Abilities/Enemy/GP_EnemyAttack.h"
#include "AbilitySystem/Abilities/Enemy/GP_SearchForTarget.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AnimNotify/GP_MeleeAttackNotifyState.h"
#include "Character/GP_EnemyCharacter.h"
#include "Character/GP_PlayerCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameplayEffectExtension.h"
#include "GameplayTags/GPTags.h"
#include "Tests/AutomationCommon.h"

namespace GPCombatTests
{
	const TCHAR* const MapPath = TEXT("/Game/GP/Level/GASMap");
	const TCHAR* const MeleeEnemyPath = TEXT("/Game/GP/Character/EnemyCharacter/BP_Enemy_Melee.BP_Enemy_Melee_C");
	const TCHAR* const ProjectilePath = TEXT("/Game/GP/GameObject/BP_GP_Projectile.BP_GP_Projectile_C");

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	// 체력에 적용된 데미지 기록
	struct FDamageRecord
	{
		float Amount = 0.f;
		TWeakObjectPtr<AActor> InstigatorAvatar;
	};

	struct FScenario : TSharedFromThis<FScenario>
	{
		FAutomationTestBase* Test = nullptr;
		TWeakObjectPtr<AGP_PlayerCharacter> Player;
		TWeakObjectPtr<AGP_EnemyCharacter> Enemy;
		TArray<FDamageRecord> Damages;
		int32 Step = 0;
		int32 Count = 0;
		int32 Total = 0;
		int32 KillScoredCount = 0;
		double StepStartTime = 0.0;

		UWorld* World() const { return Player.IsValid() ? Player->GetWorld() : nullptr; }
		double Elapsed() const { return World()->GetTimeSeconds() - StepStartTime; }

		void GoTo(int32 NewStep)
		{
			Step = NewStep;
			StepStartTime = World()->GetTimeSeconds();
		}

		// 플레이어가 준비되면 배치된 적을 모두 치우고, AI를 끈 근접 적 하나를 플레이어 앞에 세운다.
		bool Prepare(float Distance)
		{
			if (!Player.IsValid())
			{
				UWorld* GameWorld = AutomationCommon::GetAnyGameWorld();
				APlayerController* PC = GameWorld ? GameWorld->GetFirstPlayerController() : nullptr;
				AGP_PlayerCharacter* Found = PC ? Cast<AGP_PlayerCharacter>(PC->GetPawn()) : nullptr;
				if (Found == nullptr || Found->GetAbilitySystemComponent() == nullptr) return false;

				Player = Found;
				GoTo(0);
				return false;
			}
			if (Elapsed() < 1.0) return false;	// 착지와 초기화 대기

			for (TActorIterator<AGP_EnemyCharacter> It(World()); It; ++It) It->Destroy();

			UClass* EnemyClass = LoadClass<AGP_EnemyCharacter>(nullptr, MeleeEnemyPath);
			if (!Test->TestNotNull(TEXT("BP_Enemy_Melee 로드"), EnemyClass)) return true;

			const FVector Location = Player->GetActorLocation() + Player->GetActorForwardVector() * Distance;
			const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
			Enemy = World()->SpawnActorDeferred<AGP_EnemyCharacter>(
				EnemyClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!Test->TestTrue(TEXT("적 스폰"), Enemy.IsValid())) return true;
			Enemy->AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;	// 기본값은 배치된 적에게만 AI 컨트롤러를 붙인다.
			Enemy->FinishSpawning(SpawnTransform);

			CancelAI();
			PlaceEnemy(Distance);
			return true;
		}

		void CancelAI() const
		{
			UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
			for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
			{
				if (Spec.Ability && Spec.Ability->IsA<UGP_SearchForTarget>()) ASC->CancelAbilityHandle(Spec.Handle);
			}
		}

		void PlaceEnemy(float Distance) const
		{
			const FVector Forward = Player->GetActorForwardVector();
			Enemy->SetActorLocationAndRotation(
				Player->GetActorLocation() + Forward * Distance, (-Forward).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		}

		void SetHealth(const AGP_BaseCharacter* Character, float Value) const
		{
			Character->GetAbilitySystemComponent()->SetNumericAttributeBase(UGP_AttributeSet::GetHealthAttribute(), Value);
		}

		// Gameplay Effect로 깎인 체력만 기록한다.
		void RecordDamage(const AGP_BaseCharacter* Target)
		{
			Target->GetAbilitySystemComponent()->GetGameplayAttributeValueChangeDelegate(UGP_AttributeSet::GetHealthAttribute())
				.AddSPLambda(this, [this](const FOnAttributeChangeData& Data)
				{
					if (Data.GEModData == nullptr || Data.NewValue >= Data.OldValue) return;

					FDamageRecord& Record = Damages.AddDefaulted_GetRef();
					Record.Amount = Data.OldValue - Data.NewValue;
					Record.InstigatorAvatar = Data.GEModData->EffectSpec.GetEffectContext().GetEffectCauser();
				});
		}

		void TestInstigators(const AActor* Expected) const
		{
			for (const FDamageRecord& Record : Damages)
			{
				Test->TestEqual(TEXT("데미지를 준 캐릭터"), GetNameSafe(Record.InstigatorAvatar.Get()), GetNameSafe(Expected));
			}
		}

		bool IsEnemyAttacking() const
		{
			for (const FGameplayAbilitySpec& Spec : Enemy->GetAbilitySystemComponent()->GetActivatableAbilities())
			{
				if (Spec.Ability && Spec.Ability->IsA<UGP_EnemyAttack>() && Spec.IsActive()) return true;
			}
			return false;
		}
	};

	TSharedRef<FScenario> Begin(FAutomationTestBase* Test)
	{
		TSharedRef<FScenario> Scenario = MakeShared<FScenario>();
		Scenario->Test = Test;
		AutomationOpenMap(MapPath, true);
		return Scenario;
	}

	void Run(TFunction<bool()> Update)
	{
		FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(MoveTemp(Update)));
	}

// 적은 맞을 때마다 피격 몽타주를 재생해야 한다. (몽타주 재생 중에 다시 맞는 경우 포함)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyHitReactRepeats, "GASPrj.Combat.EnemyHitReactRepeats", Flags)
bool FGPEnemyHitReactRepeats::RunTest(const FString&)
{
	TSharedRef<FScenario> S = Begin(this);
	Run([S, this]
	{
		constexpr int32 HitCount = 4;

		if (S->Step == 0)
		{
			if (!S->Prepare(400.f)) return false;
			if (HasAnyErrors()) return true;
			S->GoTo(1);
			return false;
		}

		UAnimInstance* Anim = S->Enemy->GetMesh()->GetAnimInstance();
		if (S->Step == 1)	// 타격
		{
			if (S->Elapsed() < 0.2) return false;

			FGameplayEventData Payload;
			Payload.Instigator = S->Player.Get();
			S->Enemy->GetAbilitySystemComponent()->HandleGameplayEvent(GPTags::Events::Enemy::HitReact, &Payload);
			++S->Count;
			S->GoTo(2);
			return false;
		}

		// 타격 직후 피격 몽타주가 재생되고 있는지 확인
		if (S->Step == 2)
		{
			if (S->Elapsed() < 0.1) return false;
			TestTrue(FString::Printf(TEXT("%d번째 타격에 피격 몽타주 재생"), S->Count), Anim->IsAnyMontagePlaying());
			S->GoTo(3);
			return false;
		}

		// 세 번째 타격은 몽타주가 끝나기 전에, 나머지는 끝난 뒤에 넣는다.
		const bool bHitDuringMontage = S->Count == 2;
		if (!bHitDuringMontage && Anim->IsAnyMontagePlaying())
		{
			if (S->Elapsed() < 5.0) return false;
			AddError(TEXT("피격 몽타주가 끝나지 않음"));
			return true;
		}
		if (S->Count >= HitCount) return true;

		S->GoTo(1);
		return false;
	});
	return true;
}

// 근접 공격 판정 구간 하나는 같은 대상을 한 번만 때려야 하고, 가해자는 공격한 적이어야 한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPEnemyMeleeHitsOnce, "GASPrj.Combat.EnemyMeleeHitsOncePerSwing", Flags)
bool FGPEnemyMeleeHitsOnce::RunTest(const FString&)
{
	TSharedRef<FScenario> S = Begin(this);
	Run([S, this]
	{
		constexpr int32 AttackCount = 8;	// 공격 몽타주가 무작위로 선택되므로 여러 번 반복
		constexpr float Distance = 120.f;

		if (S->Step == 0)
		{
			if (!S->Prepare(Distance)) return false;
			if (HasAnyErrors()) return true;
			S->RecordDamage(S->Player.Get());
			S->GoTo(1);
			return false;
		}

		if (S->Step == 1)	// 공격 시작
		{
			if (S->Elapsed() < 0.3) return false;

			S->Damages.Reset();
			S->SetHealth(S->Player.Get(), 10000.f);
			S->PlaceEnemy(Distance);
			S->Enemy->GetAbilitySystemComponent()->TryActivateAbilitiesByTag(
				GPTags::GPAbilities::Enemy::Attack.GetTag().GetSingleTagContainer());

			const UAnimMontage* Montage = S->Enemy->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage();
			if (!TestNotNull(TEXT("공격 몽타주"), Montage)) return true;

			S->Total = 0;	// 이 몽타주에 들어 있는 판정 구간 수
			for (const FAnimNotifyEvent& Notify : Montage->Notifies)
			{
				if (Notify.NotifyStateClass && Notify.NotifyStateClass->IsA<UGP_MeleeAttackNotifyState>()) ++S->Total;
			}
			S->GoTo(2);
			return false;
		}

		if (S->IsEnemyAttacking() && S->Elapsed() < 10.0) return false;

		AddInfo(FString::Printf(TEXT("공격 %d: 판정 구간 %d개, 데미지 %d회"), S->Count + 1, S->Total, S->Damages.Num()));
		TestTrue(FString::Printf(TEXT("공격 %d: 데미지 %d회가 판정 구간 %d개 이하"), S->Count + 1, S->Damages.Num(), S->Total),
			S->Damages.Num() <= S->Total);
		S->TestInstigators(S->Enemy.Get());
		S->KillScoredCount += S->Damages.Num();	// 전체 명중 횟수 누적

		if (++S->Count < AttackCount)
		{
			S->GoTo(1);
			return false;
		}
		TestTrue(TEXT("한 번 이상 명중"), S->KillScoredCount > 0);
		return true;
	});
	return true;
}

// 투사체 데미지의 가해자는 투사체를 쏜 적이어야 한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPProjectileInstigator, "GASPrj.Combat.ProjectileInstigator", Flags)
bool FGPProjectileInstigator::RunTest(const FString&)
{
	TSharedRef<FScenario> S = Begin(this);
	Run([S, this]
	{
		if (S->Step == 0)
		{
			if (!S->Prepare(600.f)) return false;
			if (HasAnyErrors()) return true;
			S->RecordDamage(S->Player.Get());
			S->SetHealth(S->Player.Get(), 10000.f);

			UClass* ProjectileClass = LoadClass<AActor>(nullptr, ProjectilePath);
			if (!TestNotNull(TEXT("BP_GP_Projectile 로드"), ProjectileClass)) return true;

			FActorSpawnParameters Params;
			Params.Owner = S->Enemy.Get();
			Params.Instigator = S->Enemy.Get();
			const FVector Forward = S->Player->GetActorForwardVector();
			S->World()->SpawnActor<AActor>(
				ProjectileClass, S->Player->GetActorLocation() + Forward * 300.f, (-Forward).Rotation(), Params);
			S->GoTo(1);
			return false;
		}

		if (S->Damages.Num() == 0 && S->Elapsed() < 2.0) return false;

		TestEqual(TEXT("투사체 명중 횟수"), S->Damages.Num(), 1);
		S->TestInstigators(S->Enemy.Get());
		return true;
	});
	return true;
}

// 플레이어 Secondary로 적을 처치하면 플레이어에게 KillScored 이벤트가 와야 한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPSecondaryKillCredit, "GASPrj.Combat.SecondaryKillCredit", Flags)
bool FGPSecondaryKillCredit::RunTest(const FString&)
{
	TSharedRef<FScenario> S = Begin(this);
	Run([S, this]
	{
		if (S->Step == 0)
		{
			if (!S->Prepare(300.f)) return false;
			if (HasAnyErrors()) return true;
			S->RecordDamage(S->Enemy.Get());
			S->SetHealth(S->Enemy.Get(), 1.f);

			UAbilitySystemComponent* ASC = S->Player->GetAbilitySystemComponent();
			ASC->GenericGameplayEventCallbacks.FindOrAdd(GPTags::Events::KillScored)
				.AddSPLambda(&S.Get(), [Scenario = &S.Get()](const FGameplayEventData*) { ++Scenario->KillScoredCount; });

			TestTrue(TEXT("Secondary 발동"),
				ASC->TryActivateAbilitiesByTag(GPTags::GPAbilities::Player::Secondary.GetTag().GetSingleTagContainer()));
			S->GoTo(1);
			return false;
		}

		if (S->Damages.Num() == 0 && S->Elapsed() < 5.0) return false;

		TestEqual(TEXT("Secondary 명중 횟수"), S->Damages.Num(), 1);
		S->TestInstigators(S->Player.Get());
		TestEqual(TEXT("플레이어가 받은 KillScored 이벤트"), S->KillScoredCount, 1);
		return true;
	});
	return true;
}

}

#endif
