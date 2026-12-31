
#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/GP_GameplayAbility.h"
#include "GP_EnemyHitReact.generated.h"


class UAbilityTask_WaitGameplayEvent;
class UAbilityTask_PlayMontageAndWait;

UCLASS()
class GASPRJ_API UGP_EnemyHitReact : public UGP_GameplayAbility
{
	GENERATED_BODY()

public:
	UGP_EnemyHitReact();
	
protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// UAbilityTask_WaitGameplayEvent Delegate Callback
	virtual void OnEventReceived(FGameplayEventData Payload) override;
	// ===================================================

	// UAbilityTask_PlayMontageAndWait Delegate callbacks
	// 이 어빌리티는 부여 시 한 번 활성화되어 계속 피격 이벤트를 기다린다.
	// 기본 구현처럼 몽타주 종료 시 EndAbility를 호출하면 두 번째 피격부터 반응하지 않으므로 아무것도 하지 않는다.
	virtual void OnMontageCompleted() override {}
	virtual void OnMontageBlendOut() override {}
	virtual void OnMontageInterrupted() override {}
	virtual void OnMontageCancelled() override {}
	// ===================================================
	
private:
	void CacheHitDirectionVectors(const AActor* Instigator);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "GP|Montage", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimMontage> HitMontage;

	FVector AvatarForwardVector;
	FVector ToInstigator;
};
