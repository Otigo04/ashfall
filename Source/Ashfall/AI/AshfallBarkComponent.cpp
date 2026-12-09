#include "AI/AshfallBarkComponent.h"
#include "Audio/AshfallAudioSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIBark, Log, All);

UAshfallBarkComponent::UAshfallBarkComponent()
{
	auto Add = [this](EAshfallBark Type, float Cooldown, std::initializer_list<const TCHAR*> Lines)
	{
		FAshfallBarkSet& Set = Sets.AddDefaulted_GetRef();
		Set.Type = Type;
		Set.Cooldown = Cooldown;
		for (const TCHAR* Text : Lines)
		{
			Set.Lines.Add(Text);
		}
	};
	Add(EAshfallBark::Spotted, 8.f, { TEXT("Contact!"), TEXT("There! Open fire!"), TEXT("I see them!") });
	Add(EAshfallBark::HeardNoise, 6.f, { TEXT("What was that?"), TEXT("You hear that?"), TEXT("Hold on...") });
	Add(EAshfallBark::CheckingNoise, 6.f, { TEXT("I'll check it out."), TEXT("Cover me, I'm looking.") });
	Add(EAshfallBark::Nothing, 8.f, { TEXT("Must be nothing."), TEXT("All clear."), TEXT("Probably rats.") });
	Add(EAshfallBark::Reload, 5.f, { TEXT("Reloading!"), TEXT("Changing mags!") });
	Add(EAshfallBark::Hit, 5.f, { TEXT("I'm hit!"), TEXT("Argh!"), TEXT("They got me!") });
	Add(EAshfallBark::Retreat, 8.f, { TEXT("Falling back!"), TEXT("Need to patch up!") });
	Add(EAshfallBark::Flank, 6.f, { TEXT("Going around!"), TEXT("I'll flank them!"), TEXT("Moving to their side!") });
	Add(EAshfallBark::Covering, 6.f, { TEXT("Covering!"), TEXT("Keeping them pinned!"), TEXT("Go, I've got you!") });
	Add(EAshfallBark::Push, 7.f, { TEXT("They're reloading, push!"), TEXT("Move in, move in!"), TEXT("Now! Get them!") });
	Add(EAshfallBark::Lost, 8.f, { TEXT("Where did they go?"), TEXT("Lost sight of them.") });
	Add(EAshfallBark::Search, 5.f, { TEXT("Check behind the crates."), TEXT("Come out, we know you're here."),
		TEXT("Checking this side.") });
	Add(EAshfallBark::ManDown, 4.f, { TEXT("Man down!"), TEXT("No! Man down!") });
	Add(EAshfallBark::Pinned, 8.f, { TEXT("I'm pinned!"), TEXT("Can't move!") });
	Add(EAshfallBark::TargetDown, 10.f, { TEXT("Target down."), TEXT("Got them.") });
	Add(EAshfallBark::Chat, 3.f, { TEXT("Long shift."), TEXT("Seen anything?"), TEXT("Boss wants this place locked down."),
		TEXT("Too quiet tonight."), TEXT("Did you check the containers?") });
	Add(EAshfallBark::ChatReply, 3.f, { TEXT("Nothing."), TEXT("Yeah, tell me about it."), TEXT("Stay sharp anyway."),
		TEXT("Not my problem."), TEXT("Twice already.") });
	Add(EAshfallBark::StaySharp, 20.f, { TEXT("They're still here somewhere."), TEXT("Stay sharp.") });
	Add(EAshfallBark::ShotAt, 5.f, { TEXT("Shots!"), TEXT("Incoming!"), TEXT("Get down!") });
}

bool UAshfallBarkComponent::Say(EAshfallBark Type)
{
	const FAshfallBarkSet* Set = Sets.FindByPredicate([Type](const FAshfallBarkSet& Entry) { return Entry.Type == Type; });
	if (!Set || Set->Lines.IsEmpty() || !GetWorld())
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float* Last = LastSaid.Find(Type);
	// urgent things are said even right after something else
	const bool bUrgent = Type == EAshfallBark::ManDown || Type == EAshfallBark::Spotted || Type == EAshfallBark::ShotAt;
	if ((Last && Now - *Last < Set->Cooldown) || (!bUrgent && Now - SaidAt < MinGap))
	{
		return false;
	}
	const int32 Index = FMath::RandHelper(Set->Lines.Num());
	Line = Set->Lines[Index];
	SaidAt = Now;
	LastSaid.Add(Type, Now);
	if (Set->Voices.IsValidIndex(Index) && Set->Voices[Index])
	{
		UAshfallAudioSubsystem::Play(this, Set->Voices[Index], GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 60.f),
			EAshfallSoundCategory::Voice);
	}
	UE_LOG(LogFIBark, Display, TEXT("[AshfallBark] %s: %s"), *GetOwner()->GetName(), *Line);
	OnBark.Broadcast(Type, Line);
	return true;
}

float UAshfallBarkComponent::GetLineAge() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() - SaidAt : 1000.f;
}
