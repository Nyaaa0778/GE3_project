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
		// 移動方向ベクトル
		Vector3 move = {0.0f, 0.0f, 0.0f};

		// 入力取得
		Input* input = Input::GetInstance();

		// X軸（左右）
		if (input->PushKey(DIK_D)) { move.x += 1.0f; }
		if (input->PushKey(DIK_A)) { move.x -= 1.0f; }

		// Y軸（上下）
		if (input->PushKey(DIK_W)) { move.y += 1.0f; }
		if (input->PushKey(DIK_S)) { move.y -= 1.0f; }

		// 斜め移動の速度を一定にするための正規化
		float length = std::sqrt(move.x * move.x + move.y * move.y);
		if (length > 0.0f)
		{
			move.x /= length;
			move.y /= length;
		}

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
	if(player->IsAlive())
	{
		player->ChangeState(std::make_unique<PlayerIdleState>());
	} else
	{
		player->ChangeState(std::make_unique<PlayerDeathState>());

	}
}
