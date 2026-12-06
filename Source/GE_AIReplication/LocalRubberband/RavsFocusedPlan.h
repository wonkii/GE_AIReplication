#pragma once
namespace RavsFocusedPlan {
constexpr const char* Conditions[]={"N0_A180","TX0250_A180","TX0500_A090","BOTH0500_A180","TX1000_A180","TX1200_A180"};
constexpr int FastModes[]={0,6,10}, DetailModes[]={0,6,7,8,9,10};
constexpr int Count=6;
constexpr int MicroConditions[]={0,1,2,5}, MicroModes[]={10,11}, ConfirmModes[]={0,10,11}, CameraConditions[]={0,2,3,5}, CameraModes[]={10,12}, CameraConfirmModes[]={0,10,12}, NanoConditions[]={4,5}, NanoModes[]={12,13}, RecoveryConfirmModes[]={0,12,13}, MotionModes[]={13,14}, MotionConfirmModes[]={0,10,12,14}, FinalConfirmModes[]={0,10,12,13,14};
constexpr int ProfileCount(int profile){return (profile==7||profile==10)?2:(profile==3||profile==5||profile==8||profile==11)?4:6;}
constexpr int ProfileModes(int profile){return (profile==3||profile==5||profile==7||profile==8||profile==10||profile==11)?2:profile==13?5:profile==12?4:profile==2?6:3;}
constexpr int ProfileRepeats(int profile){return profile==2?5:3;}
constexpr int ProfileTotal(int profile){return ProfileCount(profile)*ProfileModes(profile)*ProfileRepeats(profile);}
constexpr int ProfileConditionIndex(int profile,int slot){return (profile==7||profile==10)?NanoConditions[slot]:(profile==5||profile==8||profile==11)?CameraConditions[slot]:profile==3?MicroConditions[slot]:slot;}
constexpr int ProfileModeAt(int profile,int slot){return profile==13?FinalConfirmModes[slot]:profile==12?MotionConfirmModes[slot]:(profile==10||profile==11)?MotionModes[slot]:profile==9?RecoveryConfirmModes[slot]:(profile==7||profile==8)?NanoModes[slot]:profile==5?CameraModes[slot]:profile==6?CameraConfirmModes[slot]:profile==3?MicroModes[slot]:profile==4?ConfirmModes[slot]:profile==2?DetailModes[slot]:FastModes[slot];}
constexpr int ProfileCondition(int trial,int profile){const int count=ProfileCount(profile),block=trial/ProfileModes(profile);return ProfileConditionIndex(profile,(block%count+block/count)%count);}
constexpr int ProfileMode(int trial,int profile){const int n=ProfileModes(profile),block=trial/n;if(profile==13)return ProfileModeAt(profile,(trial%n+ProfileCondition(trial,profile)+2*(block/ProfileCount(profile)))%n);return ProfileModeAt(profile,(trial%n+block+((profile==3||profile==5||profile==7||profile==8||profile==10||profile==11)?block/ProfileCount(profile):0))%n);}
constexpr int ReferenceMode(int profile){return (profile==10||profile==11)?13:(profile==7||profile==8)?12:(profile==3||profile==5)?10:0;}

constexpr int Modes(bool detail){return detail?6:3;}
constexpr int Repeats(bool detail){return detail?5:3;}
constexpr int Total(bool detail){return Count*Modes(detail)*Repeats(detail);}
constexpr int Condition(int trial,bool detail){const int block=trial/Modes(detail);return (block%Count+block/Count)%Count;}
constexpr int Mode(int trial,bool detail){const int n=Modes(detail),block=trial/n,slot=(trial%n+block)%n;return detail?DetailModes[slot]:FastModes[slot];}
}
