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

// FILE: SplitStrike.h ////////////////////////////////////////////////////////////////////////////
// Desc: Multi-target ("split") strike for jets: the player picks several targets and how
//       many missiles each gets; the logic shares those missiles out over the selected jets.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>

class Object;
class Player;
class AIGroup;
class GameMessage;

namespace SplitStrike
{
	enum
	{
		MAX_TARGETS = 64,
		MAX_MISSILES_PER_TARGET = 99
	};

	/// Can this object take part in a split strike: any jet (not helicopters) with clip weapons.
	Bool isCapable(const Object* obj);

	/// Does the jet have a clip weapon that can hit the ground (for ground spots)?
	Bool canHitGround(const Object* obj);

	/// Missiles left in the jet's clip(s).
	Int getRemainingMissiles(const Object* obj);

	/// One target of a plan: a unit (obj) or a spot on the ground (obj == nullptr, pos).
	struct PlanTarget
	{
		Object*		obj;
		Coord3D		pos;
		Int				need;
	};

	/// One leg of a jet's plan: fire `shots` at targets[target].
	struct PlanLeg
	{
		Int				target;
		Int				shots;
	};

	/// Shares the targets' missiles out over the jets (targets in order, nearest first for box picks).
	/// legs[k] gets jet k's legs in flight order. Read-only, so the client uses it to preview the plan.
	void plan(const std::vector<PlanTarget>& targets, const std::vector<Object*>& jets,
						std::vector< std::vector<PlanLeg> >& legs);

	/// Logic side of MSG_DO_SPLIT_ATTACK: assign the requested missiles to the selected jets and start them.
	void executeOrder(const GameMessage* msg, const Player* player, AIGroup* group);
}
