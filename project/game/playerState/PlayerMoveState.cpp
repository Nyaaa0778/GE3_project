#include "PlayerMoveState.h"

#include <cmath>
#include <algorithm>

#include <Input.h>
#include <GlobalVariables.h>

#include "Player.h"
#include "PlayerIdleState.h"
#include "PlayerDeathState.h"

using namespace MyEngine;

void PlayerMoveState::Enter(Player* player) {
}

void PlayerMoveState::Update(Player* player) {
	if(player->IsAlive())
	{
		// 移動方向ベクトル（オートプレイ時は自動入力、通常時はWASD入力）
		Vector2 moveInput = player->GetMoveInput();
		Vector3 move = {moveInput.x, moveInput.y, 0.0f};

		// GlobalVariables から移動パラメータを取得
		GlobalVariables* gv = GlobalVariables::GetInstance();
		float moveSpeed = gv->GetFloatValue("Player", "MoveSpeed", kBaseSpeed);
		float moveLimitX = gv->GetFloatValue("Player", "MoveLimitX", kMoveLimitX);
		float moveLimitY = gv->GetFloatValue("Player", "MoveLimitY", kMoveLimitY);

		// 速度を適用して移動
		player->GetWorldTransform()->translation.x += move.x * moveSpeed;
		player->GetWorldTransform()->translation.y += move.y * moveSpeed;

		// 範囲を超えないように制限
		player->GetWorldTransform()->translation.x = std::clamp(player->GetWorldTransform()->translation.x, -moveLimitX, moveLimitX);
		player->GetWorldTransform()->translation.y = std::clamp(player->GetWorldTransform()->translation.y, -moveLimitY, moveLimitY);
	} else
	{
		player->ChangeState(std::make_unique<PlayerDeathState>());
	}
}

void PlayerMoveState::Exit(Player* player) {
}
