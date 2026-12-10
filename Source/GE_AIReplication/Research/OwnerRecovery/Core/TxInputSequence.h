#pragma once
#include "CoreMinimal.h"
#include "MoverTypes.h"
#include "Serialization/Archive.h"
#include "TxInputSequence.generated.h"

// Diagnostic marker piggybacked on native NP input history. Not a movement command or client location.
USTRUCT()
struct GE_AIREPLICATION_API FTxInputSequence : public FMoverDataStructBase
{
    GENERATED_BODY()
    UPROPERTY() uint32 Sequence=0;
    virtual FMoverDataStructBase* Clone() const override { return new FTxInputSequence(*this); }
    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
    virtual bool ShouldReconcile(const FMoverDataStructBase&) const override { return false; }
    virtual void Interpolate(const FMoverDataStructBase& From,const FMoverDataStructBase& To,float Pct) override
    { Sequence=static_cast<const FTxInputSequence&>(Pct<1.f?From:To).Sequence; }
    virtual void Merge(const FMoverDataStructBase&) override {}
    virtual bool NetSerialize(FArchive& Ar, UPackageMap*, bool& bOutSuccess) override
    { Ar << Sequence; bOutSuccess=!Ar.IsError(); return bOutSuccess; }
};
template<> struct TStructOpsTypeTraits<FTxInputSequence> : TStructOpsTypeTraitsBase2<FTxInputSequence>
{ enum { WithNetSerializer=true, WithCopy=true }; };
