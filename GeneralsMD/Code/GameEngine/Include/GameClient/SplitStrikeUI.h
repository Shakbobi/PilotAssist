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

// FILE: SplitStrikeUI.h //////////////////////////////////////////////////////////////////////////
// Desc: Client side of the multi-target ("split") strike: the Strike Plan button (or K) opens a
//       targeting mode for the selected jets; clicks mark targets one missile at a time; the button,
//       K or Enter launches.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/MessageStream.h"

class SplitStrikeTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage *msg) override;
	virtual ~SplitStrikeTranslator() override { }
};

namespace SplitStrikeUI
{
	enum { PLANNED_PIP_COLOR = 0xFFFF5A46 };	///< tint for ammo pips that are part of the plan (ARGB)

	Bool isActive();
	void cancel();
	void draw();					///< called from InGameUI::postDraw
	Int getCursor();			///< Mouse::MouseCursor for InGameUI::createCommandHint while the mode is active
	Int getPlannedShots(ObjectID jet);	///< missiles of this jet the current plan uses (0 when not planning)
	Bool selectionCanPlan();	///< the selection is one kind of strike-capable plane of ours
	void toggle();				///< the Strike Plan button / K: open the mode, or launch
}
