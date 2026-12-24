; Night Sky Cycler
; Copyright (C) 2026 NightSkyCycler authors
; SPDX-License-Identifier: GPL-3.0-or-later
;
; This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
; License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
; version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
; This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
; warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
; You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
; <https://www.gnu.org/licenses/>.

Scriptname NightSkyCyclerMCM extends MCM_ConfigBase
{MCM Helper menu for Night Sky Cycler. All settings live in Data\MCM\Settings\NightSkyCycler.ini (ModSetting*); the DLL
reads that file. This script refreshes the DLL, fills the display-only [Runtime] strings and runs the buttons.
Every event, button and changed value is logged to NightSkyCycler.log ("mcm: ...") and the Papyrus log.}

; Group-condition drivers (config.json hiddenToggle controls read these as PropertyValueBool).
bool Property pGrpFixed = false Auto         ; iMode = 3 (Always the same)
bool Property pGrpPositional = false Auto    ; iMode = 4 (Positional)
bool Property pGrpNotFixed = true Auto       ; the sky changes with time (iMode not 3, not 4)
bool Property pGrpAnimOn = true Auto         ; [Anim] iMode > 0
bool Property pGrpVisibleTrans = true Auto   ; iTransition = 2 (visible)
bool Property pGrpTwinkleOn = true Auto      ; [Twinkle] bEnabled
bool Property pGrpEverySec = true Auto       ; not fixed and iChangeUnit = 0 (seconds)
bool Property pGrpEveryMin = false Auto       ; not fixed and iChangeUnit = 1 (minutes)
bool Property pGrpEveryNight = false Auto      ; not fixed and iChangeUnit = 2 (nights)

bool resetAsked = false    ; "Reset to defaults" was clicked once and waits for the second click

; ---------------------------------------------------------------- logging

Function L(string a_msg)
	NightSkyCycler.Log(a_msg)
	Debug.Trace("[NightSkyCyclerMCM] " + a_msg)
EndFunction

; value of a setting id like "iMode:General" as text, by its type letter
string Function ValueText(string a_id)
	string c = StringUtil.GetNthChar(a_id, 0)
	if c == "b"
		return GetModSettingBool(a_id) as string
	elseif c == "i"
		return GetModSettingInt(a_id) as string
	elseif c == "f"
		return GetModSettingFloat(a_id) as string
	endif
	return "'" + GetModSettingString(a_id) + "'"
EndFunction

; ---------------------------------------------------------------- events

Event OnConfigInit()
	L("config init")   ; session 23b: no Refresh() here (it delayed the menu's registration); OnConfigOpen refreshes
EndEvent

Event OnConfigOpen()
	L("menu opened; sky now '" + NightSkyCycler.GetCurrentSkyId() + "', mode " + GetModSettingInt("iMode:General") + ", transition " + GetModSettingInt("iTransition:General") + ", held " + NightSkyCycler.IsHeld())
	Refresh()
EndEvent

Event OnConfigClose()
	L("menu closed")
EndEvent

Event OnPageSelect(string a_page)
	L("page '" + a_page + "'")
	resetAsked = false
	SetModSettingString("sReload:Runtime", "Click")
	Refresh()
EndEvent

Event OnSettingChange(string a_ID)
	; MCM Helper has already written the value to Data\MCM\Settings\NightSkyCycler.ini.
	L("changed " + a_ID + " = " + ValueText(a_ID))
	resetAsked = false
	if a_ID == "iMode:General" && GetModSettingInt(a_ID) == 3
		SetModSettingString("sFixedSky:General", NightSkyCycler.GetTargetSkyId())   ; the sky up now stays
	endif
	NightSkyCycler.ReloadSettings()
	string groupsBefore = GroupText()
	Refresh()
	if GroupText() != groupsBefore
		ForcePageReset() ; a hide/show condition changed: rebuild the page
	else
		RefreshMenu()
	endif
EndEvent

string Function GroupText()
	return pGrpFixed + "" + pGrpPositional + pGrpNotFixed + pGrpAnimOn + pGrpVisibleTrans + pGrpTwinkleOn + pGrpEverySec + pGrpEveryMin + pGrpEveryNight
EndFunction

; ---------------------------------------------------------------- state mirrored for the menu

Function Refresh()
	int mode = GetModSettingInt("iMode:General")
	pGrpFixed = mode == 3
	bool rotates = mode != 3 && mode != 4
	pGrpNotFixed = rotates
	pGrpPositional = mode == 4
	int unit = GetModSettingInt("iChangeUnit:General")
	pGrpEverySec = rotates && unit == 0
	pGrpEveryMin = rotates && unit == 1
	pGrpEveryNight = rotates && unit == 2
	pGrpAnimOn = false ; session 18: no Animation page (no released sky has image animations)
	pGrpVisibleTrans = GetModSettingInt("iTransition:General") == 2
	pGrpTwinkleOn = GetModSettingBool("bEnabled:Twinkle")

	; Text controls read these [Runtime] strings (display only; the DLL ignores [Runtime]).
	string now = NightSkyCycler.GetCurrentSkyName()
	string target = NightSkyCycler.GetTargetSkyName()
	string shown = now
	if target != "" && target != now
		shown = target + " (when you close the menu)"
	endif
	SetModSettingString("sTonight:Runtime", shown)
	string fam = NightSkyCycler.GetCurrentFamily()
	string famLabel = GetModSettingString("sLabel_" + fam + ":Families")
	if famLabel == ""
		famLabel = fam
	endif
	SetModSettingString("sFamily:Runtime", famLabel)
	SetModSettingString("sVersion:Runtime", NightSkyCycler.GetVersion())
	if NightSkyCycler.IsHeld()
		SetModSettingString("sHold:Runtime", "Kept (click to resume)")
	else
		SetModSettingString("sHold:Runtime", "Click")
	endif
	if resetAsked
		SetModSettingString("sReset:Runtime", "Click again to reset")
	else
		SetModSettingString("sReset:Runtime", "Click")
	endif
	if mode == 4
		SetModSettingString("sPlace:Runtime", NightSkyCycler.GetPlace())
	endif
	string fixedId = GetModSettingString("sFixedSky:General")
	string fixedName = "(none: use the button)"
	if fixedId != ""
		fixedName = SkyNameOf(fixedId)
	endif
	SetModSettingString("sFixedName:Runtime", fixedName)
EndFunction

string Function SkyNameOf(string a_id)
	int n = NightSkyCycler.GetSkyCount()
	int i = 0
	while i < n
		if NightSkyCycler.GetSkyIdAt(i) == a_id
			return NightSkyCycler.GetSkyNameAt(i)
		endif
		i += 1
	endwhile
	return a_id + " (not installed)"
EndFunction

; ---------------------------------------------------------------- buttons (config.json "action": CallFunction)

Function OnNextSky()
	NightSkyCycler.NextSky()
	Refresh()
	L("button: next sky -> '" + NightSkyCycler.GetTargetSkyName() + "' (arrives when the menu closes)")
	RefreshMenu()
EndFunction

Function OnPreviousSky()
	NightSkyCycler.PreviousSky()
	Refresh()
	L("button: previous sky -> '" + NightSkyCycler.GetTargetSkyName() + "' (arrives when the menu closes)")
	RefreshMenu()
EndFunction

Function OnHoldTonight()
	bool hold = !NightSkyCycler.IsHeld()
	NightSkyCycler.HoldTonight(hold)
	L("button: keep this sky = " + hold)
	Refresh()
	RefreshMenu()
EndFunction

Function OnFixCurrent()
	string id = NightSkyCycler.GetTargetSkyId()   ; also right after Next / Previous in this menu
	if id == ""
		L("button: always show current: no current sky")
		return
	endif
	SetModSettingString("sFixedSky:General", id)
	SetModSettingInt("iMode:General", 3)
	L("button: always show '" + id + "' (mode 3)")
	NightSkyCycler.ReloadSettings()
	Refresh()
	ForcePageReset()
EndFunction

Function OnReloadSkies()
	L("button: reload sky list")
	NightSkyCycler.ReloadSkies()
	SetModSettingString("sReload:Runtime", "Done when you close the menu")
	Refresh()
	RefreshMenu()
EndFunction

; Enable/disable a list of "bPack_x" / "bSky_x" style booleans: a_section "Packs", a_prefix "bPack_", a_csv "milkyway,calm".
Function EnableList(string a_section, string a_prefix, string a_csv)
	SetList(a_section, a_prefix, a_csv, true)
EndFunction

Function DisableList(string a_section, string a_prefix, string a_csv)
	SetList(a_section, a_prefix, a_csv, false)
EndFunction

Function SetList(string a_section, string a_prefix, string a_csv, bool a_value)
	string[] items = StringUtil.Split(a_csv, ",")
	int i = 0
	while i < items.Length
		if items[i] != ""
			SetModSettingBool(a_prefix + items[i] + ":" + a_section, a_value)
		endif
		i += 1
	endwhile
	L("button: " + a_prefix + "* (" + items.Length + " items) = " + a_value)
	NightSkyCycler.ReloadSettings()
	RefreshMenu()
EndFunction

; Every setting back to its default. No ShowMessage here: in VR that dialog came back "cancelled" at once (0.9.5 test), so
; the button asks for a second click instead. The defaults come from settings.ini (written by gen_config.py), the DLL lists
; what differs from them: nothing to keep in step by hand.
Function OnResetDefaults()
	if !resetAsked
		resetAsked = true
		L("button: reset to defaults, first click")
		Refresh()
		RefreshMenu()
		return
	endif
	resetAsked = false
	string[] items = NightSkyCycler.GetChangedSettings()
	int i = 0
	while i < items.Length
		int eq = StringUtil.Find(items[i], "=")
		string id = StringUtil.Substring(items[i], 0, eq)
		string value = ""
		if eq + 1 < StringUtil.GetLength(items[i])
			value = StringUtil.Substring(items[i], eq + 1)
		endif
		string c = StringUtil.GetNthChar(id, 0)
		if c == "b"
			SetModSettingBool(id, value as int != 0)
		elseif c == "i"
			SetModSettingInt(id, value as int)
		elseif c == "f"
			SetModSettingFloat(id, value as float)
		else
			SetModSettingString(id, value)
		endif
		i += 1
	endwhile
	NightSkyCycler.ResetSession()
	NightSkyCycler.ReloadSettings()
	L("button: reset to defaults done (" + items.Length + " settings)")
	Refresh()
	ForcePageReset()
EndFunction
