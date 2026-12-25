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

// FILE: SplitStrikeTranslator.cpp ////////////////////////////////////////////////////////////////
// Desc: Client side of the multi-target ("split") strike for jets. It works like the game's own
//       targeting modes:
//
//   Strike Plan button or K   open the plan (the button shows pushed); again launches
//   Left-click                give a target the missiles that destroy it (its health, armor,
//                             upgrades and ranks counted); again: one more. Open ground: a spot
//   Drag a box                every enemy inside gets what destroys it, nearest first
//   Point at a target + 1..9  that target gets exactly that many missiles (0 takes it off); a
//                             second digit within a second makes two-digit counts (1, 5 -> 15)
//   Ctrl + 1..9 at a target   every enemy of that type on the screen gets that many (also 2 digits)
//   Double-click a target     every enemy of that type on the screen gets what destroys it
//   U / I / B                 every enemy vehicle and aircraft / infantryman / building on the
//                             screen gets what destroys it (marked ones keep their count)
//   Right-click on a target   one less missile; on open ground: cancel
//   Enter                     launch
//   Esc                       cancel
// Away from a target the number keys still pick control groups. Only a selection of one kind of
// plane gets a plan (the logic refuses mixed ones too).
//
// Over each marked target sits one of the game's ammo pips and its count; the jets' own ammo pips turn red for
// the missiles the plan takes from them. The totals sit in a box in the game's tooltip style above
// the command bar. After launch the counts over the targets go down as the missiles go.
//
// The order goes to the logic as one MSG_DO_SPLIT_ATTACK; SplitStrike::executeOrder shares the
// missiles out over the jets there, so every machine in a network game does the same thing. The
// UI previews that share with the same SplitStrike::plan.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "Common/GameAudio.h"
#include "Common/Geometry.h"
#include "Common/MiscAudio.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/SplitStrikeUI.h"
#include "GameClient/View.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/SplitStrike.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/Module/JetAIUpdate.h"

#include <algorithm>

namespace
{
	struct MarkedTarget
	{
		ObjectID	id;					// INVALID_ID: a spot on the ground (force fire)
		Coord3D		pos;
		Int				missiles;
	};

	const Real SPOT_MERGE_DIST = 25.0f;		// clicking this close to a marked spot adds to it

	Bool												s_active = FALSE;
	std::vector<MarkedTarget>		s_targets;
	Bool												s_leftDown = FALSE;	// left button held in strike mode (box drag)
	ICoord2D										s_leftDownPos;

	// The plan preview, rebuilt every frame while planning (SplitStrike::plan, as the logic will run it).
	std::vector<ObjectID>				s_planJets;
	std::vector<Int>						s_planJetShots;			// per s_planJets
	std::vector<Int>						s_planTargetShots;	// per s_targets: missiles the jets can actually give it

	// The numbers box: our own copy of the command bar's tooltip window.
	WindowLayout*								s_box = nullptr;
	ICoord2D										s_boxPos, s_boxSize, s_descSize;
	Color												s_descColor = 0, s_descBorder = 0;

	//-----------------------------------------------------------------------------------------------
	/** The local player's strike-capable jets in the current selection. */
	void getSelectedJets(std::vector<Object*>& out)
	{
		// Only when everything selected is one kind of strike-capable plane of ours; otherwise none.
		out.clear();
		const Player* local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		const DrawableList* list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr;
		if (local == nullptr || list == nullptr)
			return;
		for (DrawableList::const_iterator it = list->begin(); it != list->end(); ++it)
		{
			Object* obj = (*it) ? (*it)->getObject() : nullptr;
			if (obj == nullptr)
				continue;
			if (!SplitStrike::isCapable(obj) || obj->getControllingPlayer() != local ||
					(!out.empty() && !obj->getTemplate()->isEquivalentTo(out[0]->getTemplate())))
			{
				out.clear();
				return;
			}
			out.push_back(obj);
		}
	}

	Int countMissiles(const std::vector<Object*>& jets)
	{
		Int total = 0;
		for (size_t i = 0; i < jets.size(); ++i)
			total += SplitStrike::getRemainingMissiles(jets[i]);
		return total;
	}

	Int countAssigned()
	{
		Int total = 0;
		for (size_t i = 0; i < s_targets.size(); ++i)
			total += s_targets[i].missiles;
		return total;
	}

	Bool anyCanHitGround(const std::vector<Object*>& jets)
	{
		for (size_t j = 0; j < jets.size(); ++j)
			if (SplitStrike::canHitGround(jets[j]))
				return TRUE;
		return FALSE;
	}

	void playNoCanDo()
	{
		if (TheAudio)
			TheAudio->addAudioEvent(&TheAudio->getMiscAudio()->m_noCanDoSound);
	}

	/** Brief red flash on a target, the way the game flashes a unit you order an attack on. */
	void flashTarget(ObjectID id)
	{
		Object* obj = (id == INVALID_ID) ? nullptr : TheGameLogic->findObjectByID(id);
		Drawable* draw = obj ? obj->getDrawable() : nullptr;
		if (draw)
		{
			RGBColor red;
			red.red = 1.0f;
			red.green = 0.15f;
			red.blue = 0.1f;
			draw->flashAsSelected(&red);
		}
	}

	//-----------------------------------------------------------------------------------------------
	void addMissiles(ObjectID id, Int missiles)
	{
		for (size_t i = 0; i < s_targets.size(); ++i)
		{
			if (s_targets[i].id == id)
			{
				s_targets[i].missiles = min(s_targets[i].missiles + missiles, (Int)SplitStrike::MAX_MISSILES_PER_TARGET);
				return;
			}
		}
		if ((Int)s_targets.size() < SplitStrike::MAX_TARGETS)
		{
			MarkedTarget m;
			m.id = id;
			m.pos.zero();
			m.missiles = missiles;
			s_targets.push_back(m);
			flashTarget(id);
		}
	}

	void addSpotMissiles(const Coord3D& pos, Int missiles)
	{
		for (size_t i = 0; i < s_targets.size(); ++i)
		{
			const Real dx = s_targets[i].pos.x - pos.x, dy = s_targets[i].pos.y - pos.y;
			if (s_targets[i].id == INVALID_ID && dx * dx + dy * dy < SPOT_MERGE_DIST * SPOT_MERGE_DIST)
			{
				s_targets[i].missiles = min(s_targets[i].missiles + missiles, (Int)SplitStrike::MAX_MISSILES_PER_TARGET);
				return;
			}
		}
		if ((Int)s_targets.size() < SplitStrike::MAX_TARGETS)
		{
			MarkedTarget m;
			m.id = INVALID_ID;
			m.pos = pos;
			m.missiles = missiles;
			s_targets.push_back(m);
		}
	}

	/** Takes missiles off target i, dropping it at zero. */
	void removeMissiles(Int i, Int missiles)
	{
		s_targets[i].missiles -= missiles;
		if (s_targets[i].missiles <= 0)
			s_targets.erase(s_targets.begin() + i);
	}

	/** Target i (or the unit, if not marked yet) gets exactly n missiles; 0 takes it off. */
	void setMissiles(ObjectID id, Int n)
	{
		n = min(n, (Int)SplitStrike::MAX_MISSILES_PER_TARGET);
		for (size_t i = 0; i < s_targets.size(); ++i)
		{
			if (s_targets[i].id == id)
			{
				if (n <= 0)
					s_targets.erase(s_targets.begin() + i);
				else
					s_targets[i].missiles = n;
				return;
			}
		}
		if (n > 0)
			addMissiles(id, n);
	}

	void pruneDeadTargets()
	{
		for (size_t i = 0; i < s_targets.size(); )
		{
			Object* obj = (s_targets[i].id == INVALID_ID) ? nullptr : TheGameLogic->findObjectByID(s_targets[i].id);
			if (s_targets[i].id != INVALID_ID && (obj == nullptr || obj->isEffectivelyDead()))
				s_targets.erase(s_targets.begin() + i);
			else
				++i;
		}
	}

	//-----------------------------------------------------------------------------------------------
	/** True if at least one of the jets can attack the object. */
	Bool canStrike(Object* obj, const std::vector<Object*>& jets)
	{
		if (obj == nullptr || obj->isEffectivelyDead())
			return FALSE;
		for (size_t i = 0; i < jets.size(); ++i)
		{
			CanAttackResult r = TheActionManager->getCanAttackObject(jets[i], obj, CMD_FROM_PLAYER, ATTACK_NEW_TARGET);
			if (r != ATTACKRESULT_NOT_POSSIBLE)
				return TRUE;
		}
		return FALSE;
	}

	/** Bonus flags a missile from this weapon picks up itself when launched: upgrades such as Laser
			Guided Missiles sit on the missile (a WeaponBonusUpgrade on the projectile), not on the jet. */
	WeaponBonusConditionFlags projectileBonusFlags(const Weapon* w, const Object* jet)
	{
		const ThingTemplate* proj = w->getTemplate() ? w->getTemplate()->getProjectileTemplate() : nullptr;
		const Player* player = jet->getControllingPlayer();
		if (proj == nullptr || player == nullptr)
			return 0;
		const ModuleInfo& mi = proj->getBehaviorModuleInfo();
		for (Int i = 0; i < mi.getCount(); ++i)
		{
			if (mi.getNthName(i).compareNoCase("WeaponBonusUpgrade") != 0)
				continue;
			const UpgradeModuleData* d = static_cast<const UpgradeModuleData*>(mi.getNthData(i));
			if (d == nullptr)
				continue;
			UpgradeMaskType activation, conflicting;
			d->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
			const UpgradeMaskType& done = player->getCompletedUpgradeMask();
			const Bool on = d->m_upgradeMuxData.m_requiresAllTriggers ? done.testForAll(activation) : done.testForAny(activation);
			if (on)
				return (WeaponBonusConditionFlags)1 << WEAPONBONUSCONDITION_PLAYER_UPGRADE;
		}
		return 0;
	}

	/** Missiles that destroy "target" as it is right now: its current health (promotions raise it)
			over what one missile really does to it, from the game's own damage estimate (the jet's
			promotions and upgrades, the missile's own upgrades, the target's armor and armor upgrades), times the target's damage
			scalar (defensive battle plans and the like). With jets of different ranks the weakest one
			counts, so the number is always enough. */
	Int missilesToKill(const Object* target, const std::vector<Object*>& jets)
	{
		const BodyModuleInterface* body = target ? target->getBodyModule() : nullptr;
		if (body == nullptr)
			return 1;
		Real perMissile = 0.0f;
		for (size_t j = 0; j < jets.size(); ++j)
		{
			Real best = 0.0f;
			for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			{
				Weapon* w = jets[j]->getWeaponInWeaponSlot((WeaponSlotType)i);
				if (w == nullptr || w->getClipSize() <= 0)
					continue;
				// the bonus the missile's blast gets: the jet's flags (ranks...) plus the missile's own
				WeaponBonus bonus;
				bonus.clear();
				const WeaponBonusConditionFlags flags = jets[j]->getWeaponBonusCondition() | projectileBonusFlags(w, jets[j]);
				if (TheGlobalData->m_weaponBonusSet)
					TheGlobalData->m_weaponBonusSet->appendBonuses(flags, bonus);
				if (w->getTemplate()->getExtraBonus())
					w->getTemplate()->getExtraBonus()->appendBonuses(flags, bonus);
				const Real d = w->getTemplate()->estimateWeaponTemplateDamage(jets[j], target, nullptr, bonus);
				if (d > best)
					best = d;
			}
			if (best > 0.0f && (perMissile <= 0.0f || best < perMissile))
				perMissile = best;
		}
		perMissile *= body->getDamageScalar();
		if (perMissile <= 0.0f)
			return 1;
		Int n = (Int)ceilf(body->getHealth() / perMissile - 0.001f);
		return max(1, min(n, (Int)SplitStrike::MAX_MISSILES_PER_TARGET));
	}

	/** A target picked by click or box: an unmarked one gets what destroys it, a marked one one more. */
	void markToKill(Object* obj, const std::vector<Object*>& jets)
	{
		for (size_t i = 0; i < s_targets.size(); ++i)
			if (s_targets[i].id == obj->getID())
			{
				addMissiles(obj->getID(), 1);
				return;
			}
		addMissiles(obj->getID(), missilesToKill(obj, jets));
	}

	Object* pickObject(const ICoord2D* mouse)
	{
		Drawable* draw = TheTacticalView->pickDrawable(mouse, FALSE, PICK_TYPE_SELECTABLE);
		return draw ? draw->getObject() : nullptr;
	}

	/** Orders targets by distance from the jets' centre, nearest first, so the strike works front to back. */
	struct NearerToPoint
	{
		Coord3D c;
		Real d(const Object* o) const { const Coord3D* p = o->getPosition(); const Real dx = p->x - c.x, dy = p->y - c.y; return dx * dx + dy * dy; }
		bool operator()(const Object* a, const Object* b) const { return d(a) < d(b); }
	};
	void sortNearestFirst(std::vector<Object*>& targets, const std::vector<Object*>& jets)
	{
		if (jets.empty())
			return;
		NearerToPoint cmp;
		cmp.c.zero();
		for (size_t i = 0; i < jets.size(); ++i)
		{
			cmp.c.x += jets[i]->getPosition()->x;
			cmp.c.y += jets[i]->getPosition()->y;
		}
		cmp.c.x /= (Real)jets.size();
		cmp.c.y /= (Real)jets.size();
		std::stable_sort(targets.begin(), targets.end(), cmp);
	}

	struct BoxPick
	{
		const std::vector<Object*>* jets;
		std::vector<Object*> found;
	};
	Bool collectBoxTarget(Drawable* draw, void* userData)
	{
		BoxPick* pick = (BoxPick*)userData;
		Object* obj = draw ? draw->getObject() : nullptr;
		if (obj && obj->isKindOf(KINDOF_SELECTABLE) && canStrike(obj, *pick->jets) &&
				std::find(pick->found.begin(), pick->found.end(), obj) == pick->found.end())
			pick->found.push_back(obj);
		return FALSE;	// keep iterating
	}

	/** Typing a number: a digit pressed within a second of the last one, on the same target (or,
			with Ctrl, the same kind of target), extends it, so 1 then 5 makes 15. Client side only. */
	const UnsignedInt TYPING_MS = 1000;
	UnsignedInt									s_typedAt = 0;
	Bool												s_typedCtrl = FALSE;
	ObjectID										s_typedId = INVALID_ID;
	const ThingTemplate*				s_typedType = nullptr;
	Int													s_typedSpot = -1;
	Int													s_typedValue = 0;
	Int typedNumber(Int digit, Bool ctrl, ObjectID id, const ThingTemplate* type, Int spot)
	{
		const UnsignedInt now = timeGetTime();
		const Bool sameTarget = ctrl ? (s_typedCtrl && type == s_typedType) :
			(!s_typedCtrl && id == s_typedId && spot == s_typedSpot);
		Int value = digit;
		if (sameTarget && now - s_typedAt < TYPING_MS && s_typedValue > 0 &&
				s_typedValue * 10 + digit <= SplitStrike::MAX_MISSILES_PER_TARGET)
			value = s_typedValue * 10 + digit;
		s_typedAt = now;
		s_typedCtrl = ctrl;
		s_typedId = id;
		s_typedType = type;
		s_typedSpot = spot;
		s_typedValue = value;
		return value;
	}

	/** Every enemy of the same kind as "like" on the screen, nearest the jets first. */
	struct SameTypePick
	{
		const std::vector<Object*>* jets;
		const ThingTemplate* type;
		std::vector<Object*> found;
	};
	Bool collectSameType(Drawable* draw, void* userData)
	{
		SameTypePick* pick = (SameTypePick*)userData;
		Object* obj = draw ? draw->getObject() : nullptr;
		if (obj && obj->getTemplate()->isEquivalentTo(pick->type) && obj->isKindOf(KINDOF_SELECTABLE) &&
				canStrike(obj, *pick->jets) && std::find(pick->found.begin(), pick->found.end(), obj) == pick->found.end())
			pick->found.push_back(obj);
		return FALSE;
	}
	/** U, I, B: every enemy vehicle or aircraft (not infantry), every infantryman, or every building
			on the screen. Each one not marked yet gets what destroys it, nearest the jets first; ones
			already marked keep their count. */
	enum ScreenGroup { GROUP_UNITS, GROUP_INFANTRY, GROUP_BUILDINGS };
	struct GroupPick
	{
		const std::vector<Object*>* jets;
		ScreenGroup group;
		std::vector<Object*> found;
	};
	Bool collectGroup(Drawable* draw, void* userData)
	{
		GroupPick* pick = (GroupPick*)userData;
		Object* obj = draw ? draw->getObject() : nullptr;
		if (obj == nullptr || !obj->isKindOf(KINDOF_SELECTABLE) || !canStrike(obj, *pick->jets))
			return FALSE;
		const Bool building = obj->isKindOf(KINDOF_STRUCTURE);
		const Bool infantry = obj->isKindOf(KINDOF_INFANTRY);
		const Bool wanted = pick->group == GROUP_BUILDINGS ? building :
			pick->group == GROUP_INFANTRY ? (infantry && !building) : (!infantry && !building);
		if (wanted && std::find(pick->found.begin(), pick->found.end(), obj) == pick->found.end())
			pick->found.push_back(obj);
		return FALSE;
	}
	void markGroupOnScreen(ScreenGroup group, const std::vector<Object*>& jets)
	{
		GroupPick pick;
		pick.jets = &jets;
		pick.group = group;
		IRegion2D screen;
		TheTacticalView->getOrigin(&screen.lo.x, &screen.lo.y);
		screen.hi.x = screen.lo.x + TheTacticalView->getWidth();
		screen.hi.y = screen.lo.y + TheTacticalView->getHeight();
		TheTacticalView->iterateDrawablesInRegion(&screen, collectGroup, &pick);
		if (pick.found.empty())
		{
			playNoCanDo();
			return;
		}
		sortNearestFirst(pick.found, jets);
		for (size_t i = 0; i < pick.found.size(); ++i)
		{
			Bool marked = FALSE;
			for (size_t m = 0; m < s_targets.size(); ++m)
				if (s_targets[m].id == pick.found[i]->getID())
					marked = TRUE;
			if (!marked)
				addMissiles(pick.found[i]->getID(), missilesToKill(pick.found[i], jets));
		}
	}

	/** n < 0: each gets what destroys it. */
	void setAllOfType(Object* like, Int n, const std::vector<Object*>& jets)
	{
		SameTypePick pick;
		pick.jets = &jets;
		pick.type = like->getTemplate();
		IRegion2D screen;
		TheTacticalView->getOrigin(&screen.lo.x, &screen.lo.y);
		screen.hi.x = screen.lo.x + TheTacticalView->getWidth();
		screen.hi.y = screen.lo.y + TheTacticalView->getHeight();
		TheTacticalView->iterateDrawablesInRegion(&screen, collectSameType, &pick);
		if (std::find(pick.found.begin(), pick.found.end(), like) == pick.found.end())
			pick.found.push_back(like);
		sortNearestFirst(pick.found, jets);
		for (size_t i = 0; i < pick.found.size(); ++i)
			setMissiles(pick.found[i]->getID(), n < 0 ? missilesToKill(pick.found[i], jets) : n);
	}

	/** Marked target under the mouse (a unit, or a spot near the mouse), or -1. */
	Int pickMarkedIndex(const ICoord2D* mouse)
	{
		Object* obj = pickObject(mouse);
		if (obj != nullptr)
		{
			for (size_t i = 0; i < s_targets.size(); ++i)
				if (s_targets[i].id == obj->getID())
					return (Int)i;
		}
		for (size_t i = 0; i < s_targets.size(); ++i)
		{
			ICoord2D sp;
			if (s_targets[i].id == INVALID_ID && TheTacticalView->worldToScreen(&s_targets[i].pos, &sp) &&
					abs(sp.x - mouse->x) < 24 && abs(sp.y - mouse->y) < 24)
				return (Int)i;
		}
		return -1;
	}

	/** Is there a (non see-through) window under the mouse, e.g. the command bar? */
	Bool mouseOverWindow(const ICoord2D& mouse)
	{
		GameWindow* window = TheWindowManager ? TheWindowManager->getWindowUnderCursor(mouse.x, mouse.y) : nullptr;
		for (; window; window = window->winGetParent())
		{
			if (!BitIsSet(window->winGetStatus(), WIN_STATUS_SEE_THRU))
				return TRUE;
		}
		return FALSE;
	}

	//-----------------------------------------------------------------------------------------------
	/** Rebuilds the plan preview: how many missiles each jet gives, and each target gets. */
	void updatePlanPreview(const std::vector<Object*>& jets)
	{
		s_planJets.clear();
		s_planJetShots.clear();
		s_planTargetShots.assign(s_targets.size(), 0);

		std::vector<SplitStrike::PlanTarget> targets;
		for (size_t i = 0; i < s_targets.size(); ++i)
		{
			SplitStrike::PlanTarget t;
			t.obj = (s_targets[i].id == INVALID_ID) ? nullptr : TheGameLogic->findObjectByID(s_targets[i].id);
			t.pos = s_targets[i].pos;
			t.need = s_targets[i].missiles;
			targets.push_back(t);
		}
		std::vector<Object*> armed;
		for (size_t j = 0; j < jets.size(); ++j)
			if (SplitStrike::getRemainingMissiles(jets[j]) > 0)
				armed.push_back(jets[j]);

		std::vector< std::vector<SplitStrike::PlanLeg> > legs;
		SplitStrike::plan(targets, armed, legs);
		for (size_t j = 0; j < armed.size(); ++j)
		{
			Int shots = 0;
			for (size_t l = 0; l < legs[j].size(); ++l)
			{
				shots += legs[j][l].shots;
				s_planTargetShots[legs[j][l].target] += legs[j][l].shots;
			}
			s_planJets.push_back(armed[j]->getID());
			s_planJetShots.push_back(shots);
		}
	}

	//-----------------------------------------------------------------------------------------------
	/** The label over a target, in the game's own overhead style: one of the game's ammo pips (red
			while planning, like the planned pips over the jets) and the count in the white drop-shadow
			numerals of the control-group numbers. If the jets are short it reads "given/asked" in red. */
	void drawCount(const ICoord2D& anchor, Int count, Int given, Bool planning)
	{
		static const Image* pip = nullptr;
		if (pip == nullptr && TheMappedImageCollection)
			pip = TheMappedImageCollection->findImageByName("SCPAmmoFull");
		DisplayString* ds = TheDisplayStringManager->newDisplayString();
		if (ds == nullptr)
			return;
		Int fontSize = TheDisplay->getHeight() / 72;
		if (fontSize < 11) fontSize = 11;
		ds->setFont(TheWindowManager->winFindFont("Arial", fontSize, TRUE));
		UnicodeString text;
		const Bool isShort = planning && given < count;
		if (isShort)
			text.format(L"%d/%d", given, count);
		else
			text.format(L"%d", count);
		ds->setText(text);
		Int textW = 0, textH = 0;
		ds->getSize(&textW, &textH);
		const Int pipH = textH * 3 / 4;
		const Int pipW = pip ? max(2, pipH * pip->getImageWidth() / max(1, pip->getImageHeight())) : 0;
		const Int gap = textH / 5;
		const Int x0 = anchor.x - (pipW + gap + textW) / 2;
		const Int y0 = anchor.y - textH;
		if (pip)
		{
			const Int py = y0 + (textH - pipH) / 2;
			TheDisplay->drawImage(pip, x0, py, x0 + pipW, py + pipH, planning ? (Color)SplitStrikeUI::PLANNED_PIP_COLOR : 0xFFFFFFFF);
		}
		ds->draw(x0 + pipW + gap, y0, isShort ? GameMakeColor(255, 70, 50, 255) : GameMakeColor(255, 255, 255, 255),
			GameMakeColor(0, 0, 0, 255));
		TheDisplayStringManager->freeDisplayString(ds);
	}

	/** Screen point the pips of a target sit on: above the unit (where its health bar is), or above a spot. */
	Bool pipAnchor(ObjectID id, const Coord3D& spot, ICoord2D& out)
	{
		Coord3D pos;
		Int lift = 0;
		if (id == INVALID_ID)
		{
			pos = spot;
			lift = 14;
		}
		else
		{
			const Object* obj = TheGameLogic->findObjectByID(id);
			if (obj == nullptr || obj->isEffectivelyDead())
				return FALSE;
			pos = *obj->getPosition();
			pos.z += obj->getGeometryInfo().getMaxHeightAbovePosition() + 10.0f;
			lift = 8;	// clear of the unit's health bar
		}
		if (!TheTacticalView->worldToScreen(&pos, &out))
			return FALSE;
		out.y -= lift;
		return TRUE;
	}

	//-----------------------------------------------------------------------------------------------
	/** The numbers box: a copy of the command bar's tooltip window, so it looks like the game. */
	void hideBox()
	{
		if (s_box)
			s_box->hide(TRUE);
	}

	GameWindow* boxChild(const char* name)
	{
		return TheWindowManager->winGetWindowFromId(s_box->getFirstWindow(), TheNameKeyGenerator->nameToKey(name));
	}

	void showBox(Int planes, Int missiles, Int targets, Int assigned)
	{
		if (TheWindowManager == nullptr)
			return;
		if (s_box == nullptr)
		{
			s_box = TheWindowManager->winCreateLayout("ControlBarPopupDescription.wnd");
			if (s_box == nullptr || s_box->getFirstWindow() == nullptr)
				return;
			GameWindow* parent = s_box->getFirstWindow();
			parent->winGetPosition(&s_boxPos.x, &s_boxPos.y);
			parent->winGetSize(&s_boxSize.x, &s_boxSize.y);
			// it only shows numbers: never take clicks meant for the battlefield
			parent->winSetStatus(WIN_STATUS_NO_INPUT);
			for (GameWindow* child = parent->winGetChild(); child; child = child->winGetNext())
				child->winSetStatus(WIN_STATUS_NO_INPUT);
			GameWindow* desc = boxChild("ControlBarPopupDescription.wnd:StaticTextDescription");
			if (desc)
			{
				desc->winGetSize(&s_descSize.x, &s_descSize.y);
				s_descColor = desc->winGetEnabledTextColor();
				s_descBorder = desc->winGetEnabledTextBorderColor();
			}
			GameWindow* name = boxChild("ControlBarPopupDescription.wnd:StaticTextName");
			if (name)
				GadgetStaticTextSetText(name, UnicodeString(L"PilotAssist"));
			GameWindow* cost = boxChild("ControlBarPopupDescription.wnd:StaticTextCost");
			if (cost)
				cost->winHide(TRUE);
		}

		// the game's tooltip takes this spot when a command button is hovered
		if (TheControlBar && TheControlBar->getShowBuildTooltipLayout())
		{
			hideBox();
			return;
		}

		const Int left = missiles - assigned;
		UnicodeString text;
		text.format(L"Planes %d      Missiles %d      Targets %d\nAssigned %d      Left %d%s",
			planes, missiles, targets, assigned, left, left < 0 ? L"  (not enough missiles)" : L"");

		static UnicodeString s_lastText;
		if (text.compare(s_lastText) != 0)
		{
			s_lastText = text;
			GameWindow* parent = s_box->getFirstWindow();
			GameWindow* desc = boxChild("ControlBarPopupDescription.wnd:StaticTextDescription");
			if (desc)
			{
				// grow upwards to fit the text, the way the command bar's tooltip does
				DisplayString* measure = TheDisplayStringManager->newDisplayString();
				ICoord2D need;
				measure->setFont(desc->winGetFont());
				measure->setWordWrap(s_descSize.x - 10);
				measure->setText(text);
				measure->getSize(&need.x, &need.y);
				TheDisplayStringManager->freeDisplayString(measure);
				Int diff = need.y - s_descSize.y;
				if (diff < 0)
					diff = 0;
				parent->winSetSize(s_boxSize.x, s_boxSize.y + diff);
				parent->winSetPosition(s_boxPos.x, s_boxPos.y - diff);
				desc->winSetSize(s_descSize.x, s_descSize.y + diff);
				if (left < 0)
					desc->winSetEnabledTextColors(GameMakeColor(255, 70, 60, 255), s_descBorder);
				else
					desc->winSetEnabledTextColors(s_descColor, s_descBorder);
				GadgetStaticTextSetText(desc, text);
			}
		}
		s_box->hide(FALSE);
	}

	//-----------------------------------------------------------------------------------------------
	void launch()
	{
		pruneDeadTargets();
		if (!s_targets.empty())
		{
			Int n = (Int)s_targets.size();
			if (n > SplitStrike::MAX_TARGETS)
				n = SplitStrike::MAX_TARGETS;
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPLIT_ATTACK);
			msg->appendIntegerArgument(n);
			for (Int i = 0; i < n; ++i)
			{
				msg->appendObjectIDArgument(s_targets[i].id);
				msg->appendLocationArgument(s_targets[i].pos);
				msg->appendIntegerArgument(s_targets[i].missiles);
				flashTarget(s_targets[i].id);
			}
			pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_ATTACK_OBJECT);
		}
		SplitStrikeUI::cancel();
	}

	//-----------------------------------------------------------------------------------------------
	/** Pips over the targets of selected jets that are running a strike: missiles still to come. */
	void drawPendingPips(const std::vector<Object*>& jets)
	{
		std::vector<MarkedTarget> pending;
		for (size_t j = 0; j < jets.size(); ++j)
		{
			const JetAIUpdate* ai = jets[j]->getAIUpdateInterface()->getJetAIUpdate();
			if (ai == nullptr || !ai->hasSplitStrikeQueue())
				continue;
			const std::vector<SplitStrikeLeg>& legs = ai->getSplitStrikeLegs();
			const Int ammo = SplitStrike::getRemainingMissiles(jets[j]);
			for (Int k = ai->getSplitStrikeLegIndex(); k < (Int)legs.size(); ++k)
			{
				Int left = legs[k].m_shots;
				if (k == ai->getSplitStrikeLegIndex())
				{
					const Int fired = ai->getSplitStrikeAmmoAtLegStart() - ammo;
					if (fired > 0)
						left -= fired;
				}
				if (left <= 0)
					continue;
				size_t p = 0;
				for (; p < pending.size(); ++p)
					if (pending[p].id == legs[k].m_target &&
							(legs[k].m_target != INVALID_ID || (pending[p].pos.x == legs[k].m_pos.x && pending[p].pos.y == legs[k].m_pos.y)))
						break;
				if (p == pending.size())
				{
					MarkedTarget m;
					m.id = legs[k].m_target;
					m.pos = legs[k].m_pos;
					m.missiles = 0;
					pending.push_back(m);
				}
				pending[p].missiles += left;
			}
		}
		for (size_t p = 0; p < pending.size(); ++p)
		{
			ICoord2D anchor;
			if (pipAnchor(pending[p].id, pending[p].pos, anchor))
				drawCount(anchor, pending[p].missiles, pending[p].missiles, FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool SplitStrikeUI::isActive()
{
	return s_active;
}

//-------------------------------------------------------------------------------------------------
void SplitStrikeUI::cancel()
{
	s_active = FALSE;
	s_leftDown = FALSE;
	s_targets.clear();
	s_planJets.clear();
	s_planJetShots.clear();
	s_planTargetShots.clear();
	hideBox();
	if (TheControlBar)
		TheControlBar->markUIDirty();	// the Strike Plan button pops back up
}

//-------------------------------------------------------------------------------------------------
Bool SplitStrikeUI::selectionCanPlan()
{
	std::vector<Object*> jets;
	getSelectedJets(jets);
	return !jets.empty();
}

//-------------------------------------------------------------------------------------------------
Int SplitStrikeUI::getPlannedShots(ObjectID jet)
{
	if (!s_active)
		return 0;
	for (size_t i = 0; i < s_planJets.size(); ++i)
		if (s_planJets[i] == jet)
			return s_planJetShots[i];
	return 0;
}

//-------------------------------------------------------------------------------------------------
void SplitStrikeUI::toggle()
{
	if (TheGameLogic == nullptr || !TheGameLogic->isInGame() || TheInGameUI == nullptr)
		return;

	if (s_active)
	{
		if (s_targets.empty())
			cancel();
		else
			launch();
		return;
	}

	std::vector<Object*> jets;
	getSelectedJets(jets);
	if (jets.empty())
		return;
	TheInGameUI->setGUICommand(nullptr);
	s_targets.clear();
	s_active = TRUE;
	if (TheControlBar)
		TheControlBar->markUIDirty();	// the Strike Plan button shows pushed
}

//-------------------------------------------------------------------------------------------------
Int SplitStrikeUI::getCursor()
{
	if (!s_active || TheMouse == nullptr || TheTacticalView == nullptr)
		return Mouse::ARROW;
	std::vector<Object*> jets;
	getSelectedJets(jets);
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;

	Object* obj = pickObject(&mouse);
	if (pickMarkedIndex(&mouse) >= 0 || canStrike(obj, jets))
		return Mouse::ATTACK_OBJECT;
	if (obj == nullptr && anyCanHitGround(jets))
		return Mouse::FORCE_ATTACK_GROUND;
	return Mouse::GENERIC_INVALID;
}

//-------------------------------------------------------------------------------------------------
void SplitStrikeUI::draw()
{
	if (TheGameLogic == nullptr || !TheGameLogic->isInGame() || TheDisplayStringManager == nullptr ||
			TheWindowManager == nullptr || TheTacticalView == nullptr || TheDisplay == nullptr)
		return;

	std::vector<Object*> jets;
	getSelectedJets(jets);

	if (!s_active)
	{
		drawPendingPips(jets);
		return;
	}

	if (jets.empty())
	{
		cancel();	// selection changed: nothing left to command
		return;
	}

	pruneDeadTargets();
	updatePlanPreview(jets);

	// Over each marked target: a missile and how many it gets (red "given/asked" if the jets are short).
	for (size_t i = 0; i < s_targets.size(); ++i)
	{
		ICoord2D anchor;
		if (!pipAnchor(s_targets[i].id, s_targets[i].pos, anchor))
			continue;
		const Int covered = (i < s_planTargetShots.size()) ? s_planTargetShots[i] : 0;
		drawCount(anchor, s_targets[i].missiles, covered, TRUE);
	}

	// Box being dragged.
	if (s_leftDown && TheMouse)
	{
		const ICoord2D cur = TheMouse->getMouseStatus()->pos;
		const Int x0 = min(cur.x, s_leftDownPos.x), y0 = min(cur.y, s_leftDownPos.y);
		const Int w = abs(cur.x - s_leftDownPos.x), h = abs(cur.y - s_leftDownPos.y);
		if (w > 2 || h > 2)
		{
			TheDisplay->drawFillRect(x0, y0, w, h, GameMakeColor(255, 60, 40, 40));
			TheDisplay->drawOpenRect(x0, y0, w, h, 1.0f, GameMakeColor(255, 60, 40, 255));
		}
	}

	showBox((Int)jets.size(), countMissiles(jets), (Int)s_targets.size(), countAssigned());
}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition SplitStrikeTranslator::translateGameMessage(const GameMessage *msg)
{
	const GameMessage::Type t = msg->getType();

	if (t == GameMessage::MSG_META_TOGGLE_SPLIT_STRIKE)
	{
		SplitStrikeUI::toggle();
		return DESTROY_MESSAGE;
	}

	if (!s_active)
		return KEEP_MESSAGE;

	switch (t)
	{
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
			// our own box instead of the selection box
			s_leftDown = TRUE;
			s_leftDownPos = msg->getArgument(0)->pixel;
			return DESTROY_MESSAGE;

		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
			return DESTROY_MESSAGE;

		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK:
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DRAG:
			// a right click here removes missiles or cancels; don't let it deselect the jets (the
			// click message itself was already made from these by the meta translator)
			return DESTROY_MESSAGE;

		case GameMessage::MSG_MOUSE_LEFT_DOUBLE_CLICK:
		{
			// like the game's double-click "select all of this type": every enemy of that type on
			// the screen gets as many missiles as the one double-clicked
			s_leftDown = FALSE;
			const IRegion2D region = msg->getArgument(0)->pixelRegion;
			ICoord2D mouse = region.hi;
			std::vector<Object*> jets;
			getSelectedJets(jets);
			Object* obj = pickObject(&mouse);
			if (!canStrike(obj, jets))
				return DESTROY_MESSAGE;
			setAllOfType(obj, -1, jets);
			return DESTROY_MESSAGE;
		}

		case GameMessage::MSG_MOUSE_LEFT_CLICK:
		{
			s_leftDown = FALSE;
			IRegion2D region = msg->getArgument(0)->pixelRegion;
			std::vector<Object*> jets;
			getSelectedJets(jets);
			if (region.lo.x != region.hi.x || region.lo.y != region.hi.y)
			{
				// box: every enemy inside gets one more missile, nearest first
				BoxPick pick;
				pick.jets = &jets;
				TheTacticalView->iterateDrawablesInRegion(&region, collectBoxTarget, &pick);
				sortNearestFirst(pick.found, jets);
				for (size_t i = 0; i < pick.found.size(); ++i)
					markToKill(pick.found[i], jets);
				return DESTROY_MESSAGE;
			}

			ICoord2D mouse = region.hi;
			Object* obj = pickObject(&mouse);
			const Int marked = pickMarkedIndex(&mouse);
			if (canStrike(obj, jets))
			{
				markToKill(obj, jets);
			}
			else if (marked >= 0 && s_targets[marked].id == INVALID_ID)
			{
				s_targets[marked].missiles = min(s_targets[marked].missiles + 1, (Int)SplitStrike::MAX_MISSILES_PER_TARGET);
			}
			else
			{
				// open ground: force fire at this spot (if any selected jet can hit the ground)
				Coord3D ground;
				if (obj == nullptr && anyCanHitGround(jets) && TheTacticalView->screenToTerrain(&mouse, &ground))
					addSpotMissiles(ground, 1);
				else
					playNoCanDo();
			}
			return DESTROY_MESSAGE;
		}

		case GameMessage::MSG_MOUSE_RIGHT_CLICK:
		case GameMessage::MSG_MOUSE_RIGHT_DOUBLE_CLICK:
		{
			const IRegion2D region = msg->getArgument(0)->pixelRegion;
			if (region.lo.x != region.hi.x || region.lo.y != region.hi.y)
				return DESTROY_MESSAGE;	// a drag, not a click

			ICoord2D mouse = region.hi;
			const Int i = pickMarkedIndex(&mouse);
			if (i >= 0)
				removeMissiles(i, 1);
			else
				SplitStrikeUI::cancel();
			return DESTROY_MESSAGE;
		}

		case GameMessage::MSG_META_OPTIONS:
			SplitStrikeUI::cancel();
			return DESTROY_MESSAGE;

		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
		{
			// U / I / B (no modifier): mark a whole group on the screen; their usual hotkeys wait
			const Int key = msg->getArgument(0)->integer;
			const Int state = msg->getArgument(1)->integer;
			if ((key != KEY_U && key != KEY_I && key != KEY_B) || (state & (KEY_STATE_CONTROL | KEY_STATE_ALT | KEY_STATE_SHIFT)))
				break;
			if (t == GameMessage::MSG_RAW_KEY_DOWN && TheTacticalView)
			{
				std::vector<Object*> jets;
				getSelectedJets(jets);
				markGroupOnScreen(key == KEY_U ? GROUP_UNITS : key == KEY_I ? GROUP_INFANTRY : GROUP_BUILDINGS, jets);
			}
			return DESTROY_MESSAGE;
		}

		case GameMessage::MSG_META_CHAT_EVERYONE:
			launch();
			return DESTROY_MESSAGE;

		default:
			break;
	}

	// Number keys while pointing at a target set its count (Ctrl: every enemy of its type on the
	// screen). Pointing anywhere else they stay control-group keys.
	const Bool plain = t >= GameMessage::MSG_META_SELECT_TEAM0 && t <= GameMessage::MSG_META_SELECT_TEAM9;
	const Bool ctrl = t >= GameMessage::MSG_META_CREATE_TEAM0 && t <= GameMessage::MSG_META_CREATE_TEAM9;
	if ((plain || ctrl) && TheMouse && TheTacticalView)
	{
		const Int digit = plain ? (Int)(t - GameMessage::MSG_META_SELECT_TEAM0) : (Int)(t - GameMessage::MSG_META_CREATE_TEAM0);
		const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
		if (mouseOverWindow(mouse))
			return KEEP_MESSAGE;
		std::vector<Object*> jets;
		getSelectedJets(jets);
		Object* obj = pickObject(&mouse);
		if (canStrike(obj, jets))
		{
			const Int n = typedNumber(digit, ctrl, obj->getID(), obj->getTemplate(), -1);
			if (ctrl)
				setAllOfType(obj, n, jets);
			else
				setMissiles(obj->getID(), n);
			return DESTROY_MESSAGE;
		}
		const Int marked = pickMarkedIndex(&mouse);
		if (marked >= 0)	// a ground spot
		{
			const Int n = typedNumber(digit, FALSE, INVALID_ID, nullptr, marked);
			if (n <= 0)
				s_targets.erase(s_targets.begin() + marked);
			else
				s_targets[marked].missiles = min(n, (Int)SplitStrike::MAX_MISSILES_PER_TARGET);
			return DESTROY_MESSAGE;
		}
	}

	return KEEP_MESSAGE;
}
