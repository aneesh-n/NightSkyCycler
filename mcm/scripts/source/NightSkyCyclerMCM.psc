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
bool Property pGrpNotFixed = true Auto       ; iMode != 3
bool Property pGrpAnimOn = true Auto         ; [Anim] iMode > 0
bool Property pGrpVisibleTrans = true Auto   ; iTransition = 2 (visible)
bool Property pGrpTwinkleOn = true Auto      ; [Twinkle] bEnabled
bool Property pGrpEverySec = true Auto       ; not fixed and iChangeUnit = 0 (seconds)
bool Property pGrpEveryMin = false Auto       ; not fixed and iChangeUnit = 1 (minutes)
bool Property pGrpEveryNight = false Auto      ; not fixed and iChangeUnit = 2 (nights)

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
	Refresh()
EndEvent

Event OnSettingChange(string a_ID)
	; MCM Helper has already written the value to Data\MCM\Settings\NightSkyCycler.ini.
	L("changed " + a_ID + " = " + ValueText(a_ID))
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
	pGrpNotFixed = mode != 3
	pGrpPositional = mode == 4
	int unit = GetModSettingInt("iChangeUnit:General")
	pGrpEverySec = mode != 3 && unit == 0
	pGrpEveryMin = mode != 3 && unit == 1
	pGrpEveryNight = mode != 3 && unit == 2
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
	string id = NightSkyCycler.GetCurrentSkyId()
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

; Reset the settings of these pages. Per-family / per-sky boxes are reset with the Enable buttons.
Function OnResetDefaults()
	if !ShowMessage("Reset every Night Sky Cycler setting to its default? (Family and sky boxes stay as they are.)", true)
		L("button: reset to defaults cancelled")
		return
	endif
	SetModSettingBool("bEnabled:General", true)
	SetModSettingInt("iMode:General", 2)
	SetModSettingInt("iNightsPerSky:General", 1)
	SetModSettingInt("iChangeUnit:General", 0)
	SetModSettingInt("iEverySeconds:General", 30)
	SetModSettingInt("iEveryMinutes:General", 5)
	SetModSettingInt("iTransition:General", 2)
	SetModSettingString("sFixedSky:General", "")
	SetModSettingFloat("fFavouriteWeight:Rotation", 2.0)
	SetModSettingFloat("fBrightness:Look", 1.0)
	SetModSettingBool("bEnabled:Twinkle", true)
	SetModSettingFloat("fDepth:Twinkle", 1.0)
	SetModSettingFloat("fShare:Twinkle", 100.0)
	SetModSettingFloat("fBrightness:Stars", 1.0)
	SetModSettingFloat("fDensity:Stars", 100.0)
	SetModSettingFloat("fFaintDensity:Stars", 100.0)
	SetModSettingInt("iStyle:Transition", 0)
	SetModSettingFloat("fSeconds:Transition", 15.0)
	SetModSettingBool("bNotifySwitch:Debug", true)
	SetModSettingBool("bVerbose:Debug", false)
	L("button: reset to defaults done (mode 2 In order, transition 2 visible 15 s, change every 30 s)")
	NightSkyCycler.ReloadSettings()
	Refresh()
	ForcePageReset()
EndFunction
