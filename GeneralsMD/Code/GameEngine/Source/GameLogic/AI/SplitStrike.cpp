/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: SplitStrike.cpp //////////////////////////////////////////////////////////////////////////
// Desc: Logic side of the multi-target ("split") strike. Deterministic: runs on every machine.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "Common/ActionManager.h"
#include "GameLogic/Object.h"
#include "GameLogic/SplitStrike.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/JetAIUpdate.h"

//-------------------------------------------------------------------------------------------------
Bool SplitStrike::isCapable(const Object* obj)
{
	if (obj == nullptr || obj->isEffectivelyDead())
		return FALSE;

	const AIUpdateInterface* ai = obj->getAIUpdateInterface();
	if (ai == nullptr || ai->getJetAIUpdate() == nullptr)
		return FALSE;

	// any jet (helicopters don't use JetAIUpdate) armed with clip weapons: missiles, bombs...
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon* w = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w != nullptr && w->getClipSize() > 0)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool SplitStrike::canHitGround(const Object* obj)
{
	if (obj == nullptr)
		return FALSE;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon* w = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w != nullptr && w->getClipSize() > 0 && (w->getAntiMask() & WEAPON_ANTI_GROUND) != 0)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Int SplitStrike::getRemainingMissiles(const Object* obj)
{
	if (obj == nullptr)
		return 0;

	Int total = 0;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon* w = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w != nullptr && w->getClipSize() > 0)
			total += (Int)w->getRemainingAmmo();
	}
	return total;
}

//-------------------------------------------------------------------------------------------------
namespace
{
	Real distSqr2D(const Coord3D& a, const Coord3D& b)
	{
		const Real dx = a.x - b.x;
		const Real dy = a.y - b.y;
		return dx * dx + dy * dy;
	}
}

//-------------------------------------------------------------------------------------------------
void SplitStrike::plan(const std::vector<PlanTarget>& targets, const std::vector<Object*>& jetObjs,
											 std::vector< std::vector<PlanLeg> >& legs)
{
	const size_t numJets = jetObjs.size();
	legs.assign(numJets, std::vector<PlanLeg>());
	std::vector<Int> cap(numJets, 0);			// missiles not yet assigned
	std::vector<Coord3D> pos(numJets);		// where the jet will be when it starts its next leg
	for (size_t k = 0; k < numJets; ++k)
	{
		cap[k] = getRemainingMissiles(jetObjs[k]);
		pos[k] = *jetObjs[k]->getPosition();
	}

	// In target order: if some jet can cover the target alone, the jet with the fewest targets so far
	// takes it (nearest on a tie), so the jets work through the list side by side, front to back;
	// otherwise the jet with the most missiles left gives all it has and we repeat.
	for (size_t t = 0; t < targets.size(); ++t)
	{
		const PlanTarget& target = targets[t];
		const Coord3D& tpos = target.obj ? *target.obj->getPosition() : target.pos;
		Int need = target.need;

		// Only jets whose weapons can hit this target (an Aurora can't hit a plane, a MiG can't hit the ground...).
		std::vector<Bool> able(numJets, FALSE);
		for (size_t k = 0; k < numJets; ++k)
		{
			if (target.obj != nullptr)
				able[k] = TheActionManager->getCanAttackObject(jetObjs[k], target.obj, CMD_FROM_PLAYER, ATTACK_NEW_TARGET) != ATTACKRESULT_NOT_POSSIBLE;
			else
				able[k] = canHitGround(jetObjs[k]);
		}

		while (need > 0)
		{
			Int best = -1;
			Real bestDist = 0.0f;
			for (size_t k = 0; k < numJets; ++k)
			{
				if (!able[k] || cap[k] < need)
					continue;
				const Real d = distSqr2D(pos[k], tpos);
				if (best < 0 || legs[k].size() < legs[best].size() ||
						(legs[k].size() == legs[best].size() && d < bestDist))
				{
					best = (Int)k;
					bestDist = d;
				}
			}
			if (best < 0)
			{
				for (size_t k = 0; k < numJets; ++k)
				{
					if (!able[k] || cap[k] <= 0)
						continue;
					const Real d = distSqr2D(pos[k], tpos);
					if (best < 0 || cap[k] > cap[best] || (cap[k] == cap[best] && d < bestDist))
					{
						best = (Int)k;
						bestDist = d;
					}
				}
			}
			if (best < 0)
				break;	// every missile is spoken for

			PlanLeg leg;
			leg.target = (Int)t;
			leg.shots = (cap[best] < need) ? cap[best] : need;
			legs[best].push_back(leg);
			cap[best] -= leg.shots;
			pos[best] = tpos;
			need -= leg.shots;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void SplitStrike::executeOrder(const GameMessage* msg, const Player* player, AIGroup* group)
{
	if (msg == nullptr || player == nullptr || group == nullptr)
		return;

	const Int argCount = msg->getArgumentCount();
	if (argCount < 1)
		return;

	const Int numTargets = msg->getArgument(0)->integer;
	if (numTargets < 1 || numTargets > MAX_TARGETS || argCount < 1 + 3 * numTargets)
		return;

	// Targets, in the order the player picked them: (object or INVALID_ID, ground spot, missiles).
	std::vector<PlanTarget> targets;
	for (Int i = 0; i < numTargets; ++i)
	{
		const ObjectID id = msg->getArgument(1 + 3 * i)->objectID;
		Object* obj = (id == INVALID_ID) ? nullptr : TheGameLogic->findObjectByID(id);
		Int need = msg->getArgument(3 + 3 * i)->integer;
		if (need < 1 || (id != INVALID_ID && (obj == nullptr || obj->isEffectivelyDead())))
			continue;
		if (need > MAX_MISSILES_PER_TARGET)
			need = MAX_MISSILES_PER_TARGET;
		PlanTarget t;
		t.obj = obj;
		t.pos = obj ? *obj->getPosition() : msg->getArgument(2 + 3 * i)->location;
		t.need = need;
		targets.push_back(t);
	}
	if (targets.empty())
		return;

	// The player's jets in the selection that still have missiles.
	std::vector<Object*> jets;
	const VecObjectID& ids = group->getAllIDs();
	for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
	{
		Object* obj = TheGameLogic->findObjectByID(*it);
		if (!isCapable(obj) || obj->getControllingPlayer() != player)
			continue;
		if (obj->getAIUpdateInterface()->getJetAIUpdate() != nullptr && getRemainingMissiles(obj) > 0)
			jets.push_back(obj);
	}
	if (jets.empty())
		return;

	// One kind of plane only: a mixed selection gets no plan (the UI does not offer one either).
	for (size_t k = 1; k < jets.size(); ++k)
		if (!jets[k]->getTemplate()->isEquivalentTo(jets[0]->getTemplate()))
			return;

	std::vector< std::vector<PlanLeg> > legs;
	plan(targets, jets, legs);

	for (size_t k = 0; k < jets.size(); ++k)
	{
		if (legs[k].empty())
			continue;
		std::vector<SplitStrikeLeg> queue;
		for (size_t l = 0; l < legs[k].size(); ++l)
		{
			const PlanTarget& t = targets[legs[k][l].target];
			SplitStrikeLeg leg;
			leg.m_target = t.obj ? t.obj->getID() : INVALID_ID;
			leg.m_pos = t.pos;
			leg.m_shots = legs[k][l].shots;
			queue.push_back(leg);
		}
		jets[k]->getAIUpdateInterface()->getJetAIUpdate()->setSplitStrikeQueue(queue);
	}
}
