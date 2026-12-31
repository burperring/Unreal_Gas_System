// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GP_MeleeAttackNotifyState.generated.h"

/**
 * 
 */
UCLASS()
class GASPRJ_API UGP_MeleeAttackNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

private:
	TArray<FHitResult> PerformSphereTrace(USkeletalMeshComponent* MeshComp) const;
	void SendEventsToActors(USkeletalMeshComponent* MeshComp, const TArray<FHitResult>& Hits);

	// 이번 판정 구간에서 이미 맞은 대상.
	// NotifyState 객체는 같은 몽타주를 쓰는 모든 캐릭터가 공유하므로 메시별로 구분해서 저장한다.
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, TSet<TWeakObjectPtr<AActor>>> HitActorsByMesh;
	
	UPROPERTY(EditAnywhere, Category = "GP|Debugs")
	bool bDrawDebugs = true;
	
	UPROPERTY(EditAnywhere, Category = "GP|Socket")
	FName SocketName{"FX_Trail_01_R"};
	UPROPERTY(EditAnywhere, Category = "GP|Socket")
	float SocketExtenstionOffset{40.f};
	UPROPERTY(EditAnywhere, Category = "GP|Socket")
	float SphereTraceRadius{60.f};
};
