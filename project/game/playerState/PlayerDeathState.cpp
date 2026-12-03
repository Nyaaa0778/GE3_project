#include "PlayerDeathState.h"

#include <TimeManager.h>
using namespace MyEngine;

#include "Player.h"

void PlayerDeathState::Enter(Player* player) {
	dissolveThreshold_ = 0.0f;
	player->SetDissolveEnable(true);
	player->SetDissolveThreshold(dissolveThreshold_);
}

void PlayerDeathState::Update(Player* player) {
	if (dissolveThreshold_ >= 1.0f)
	{
		return;
	}

	float safeDuration = (std::max) (0.05f, player->GetDissolveDuration());
	float dt = TimeManager::GetInstance()->GetDeltaTime();
	dissolveThreshold_ += (1.0f / safeDuration) * dt;
	if (dissolveThreshold_ > 1.0f)
	{
		dissolveThreshold_ = 1.0f;
	}

	player->SetDissolveThreshold(dissolveThreshold_);
}

void PlayerDeathState::Exit(Player* player) {
}