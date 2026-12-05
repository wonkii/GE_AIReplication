"""Read-only audit of the user's installed UE source. No engine modifications or rebuild.
Prints exact file hashes and matching line numbers with optional short source context.
Keep engine source private and share only where permitted by your Unreal license.
"""
import argparse, hashlib, re
from pathlib import Path

TARGETS={
 'NetworkPredictionSettings.h':r'\b(bEnableFixedTickSmoothing|FixedTickInputSendCount|MaximumRemoteInputFaultLimit|PreferredTickingPolicy)\b',
 'NetworkPredictionTickState.h':r'\b(Offset|PendingFrame|GetNextTimeStep|GetNextServiceTimeStep)\b',
 'NetworkPredictionWorldManager.cpp':r'\b(LastFixedTickOffset|FixedTickState\.Offset|FixedTickState\.PendingFrame|FinalizeSmoothingFrame|FixedRollback|UpdateSmoothing)\b',
 'NetworkPredictionWorldManager.h':r'\b(GetFixedTickState|GetSettings|FixedSmoothing|ConfigureInstance)\b',
 'NetworkPredictionService_Rollback.inl':r'\b(ShouldReconcile|Rollback|StepRollback|RestoreFrame|BeginRollback|EndRollback|Resimulate)\b',
 'NetworkPredictionService_Input.inl':r'\b(InputFault|FaultLimit|LastConsumedFrame|LastReceivedFrame)\b',
 'NetworkPredictionService_Smooth.inl':r'\b(UpdateSmoothing|FinalizeSmoothingFrame|DisableSmoothing|Interpolate)\b',
 'NetworkPredictionSerialization.h':r'\b(FixedTickInputSendCount|LastReceivedFrame|LastConsumedFrame|Offset|PendingFrame)\b',
 'MoverNetworkPredictionLiaison.cpp':r'\b(ShouldReconcile|RestoreFrame|FinalizeFrame|FinalizeSmoothingFrame|SimulationTick)\b',
 'MoverComponent.cpp':r'\b(FinalizeFrame|FinalizeSmoothingFrame|OnPostSimulationRollback|OnPreSimulationTick|OnPostSimulationTick|OnPostFinalize|bIsResimulating|bIsFirstResimFrame)\b',
 'MoverComponent.h':r'\b(FMover_OnPreSimTick|FMover_OnPostFinalize|FMover_OnPostSimTick|FMover_OnPostSimRollback)\b',
 'MoverDataModelTypes.cpp':r'\b(ShouldReconcile|Interpolate)\b',
 'MoverTypes.h':r'\b(bIsResimulating|bIsFirstResimFrame|ServerFrame|BaseSimTimeMs)\b',
}

def collect(engine,context):
    roots=[engine/'Plugins/Runtime/NetworkPrediction/Source/NetworkPrediction',engine/'Plugins/Experimental/Mover/Source/Mover']
    out=['UE source audit (read only). Paths relative to Engine. Do not publish engine code.']
    count=0
    for name,pattern in TARGETS.items():
        paths=[p for root in roots if root.is_dir() for p in root.rglob(name)]
        if not paths: out.append(f'\nMISSING: {name}');continue
        for p in paths:
            raw=p.read_bytes();lines=raw.decode('utf-8-sig',errors='replace').splitlines();hits=[i for i,x in enumerate(lines) if re.search(pattern,x)]
            out.append(f'\n{p.relative_to(engine)} | SHA256 {hashlib.sha256(raw).hexdigest()} | {len(lines)} lines | {len(hits)} matches');count+=1
            if context:
                include=sorted({j for i in hits for j in range(max(0,i-context),min(len(lines),i+context+1))})
                prev=-2
                for j in include:
                    if j!=prev+1:out.append('...')
                    out.append(f'{j+1:5}: {lines[j]}');prev=j
            else:
                for i in hits:out.append(f'{i+1:5}: {lines[i].strip()}')
    if not count:raise ValueError('No UE plugin sources found; verify --engine points at Engine directory, not project.')
    return '\n'.join(out)+'\n',count

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--engine',type=Path,default=Path(r'C:\Program Files\Epic Games\Engines\UE_5.8\Engine'));a.add_argument('--context',type=int,default=0,choices=range(0,9));a.add_argument('--out',type=Path,default=Path('Saved/Experiments/MoverEngineContext.txt'));args=a.parse_args()
    text,count=collect(args.engine,args.context);args.out.parent.mkdir(parents=True,exist_ok=True);args.out.write_text(text,encoding='utf-8');print(f'{count} source files indexed: {args.out}')
if __name__=='__main__':main()
