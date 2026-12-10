#pragma once
#include "CoreMinimal.h"
#include "MoverTypes.h"
#include "Serialization/Archive.h"
#include "ABCWalkInput.generated.h"

// Only present in the ABC demo. The actual movement magnitude is carried by
// FCharacterDefaultInputs; this bit also carries the requested state at rest.
USTRUCT()
struct GE_AIREPLICATION_API FABCWalkInput : public FMoverDataStructBase
{
    GENERATED_BODY()
    UPROPERTY() bool bWalk=false;
    virtual FMoverDataStructBase* Clone() const override { return new FABCWalkInput(*this); }
    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
    virtual bool ShouldReconcile(const FMoverDataStructBase&) const override { return false; }
    virtual void Interpolate(const FMoverDataStructBase& From,const FMoverDataStructBase& To,float Pct) override
    { bWalk=static_cast<const FABCWalkInput&>(Pct<1.f?From:To).bWalk; }
    virtual void Merge(const FMoverDataStructBase&) override {}
    virtual bool NetSerialize(FArchive& Ar, UPackageMap*, bool& bOutSuccess) override
    { uint8 Bit=bWalk?1:0; Ar.SerializeBits(&Bit,1); if (Ar.IsLoading()) bWalk=Bit!=0; bOutSuccess=!Ar.IsError(); return bOutSuccess; }
};
template<> struct TStructOpsTypeTraits<FABCWalkInput> : TStructOpsTypeTraitsBase2<FABCWalkInput>
{ enum { WithNetSerializer=true, WithCopy=true }; };
