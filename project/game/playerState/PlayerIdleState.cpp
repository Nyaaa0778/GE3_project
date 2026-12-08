#include "PlayerIdleState.h"

#include <cmath>
#include <memory>

#include <Input.h>

#include "Player.h"
#include "PlayerMoveState.h"
#include "PlayerDeathState.h"

using namespace MyEngine;

void PlayerIdleState::Enter(Player* player) {
}

void PlayerIdleState::Update(Player* player) {
	if(player->IsAlive())
	{
		Vector2 moveInput = player->GetMoveInput();
		if (player->IsAutoPlayEnabled() ||
			std::abs(moveInput.x) > 0.01f || std::abs(moveInput.y) > 0.01f)
		{
			player->ChangeState(std::make_unique<PlayerMoveState>());
		}
	} else
	{
		player->ChangeState(std::make_unique<PlayerDeathState>());
	}

}

void PlayerIdleState::Exit(Player* player) {
}
