# Night Sky Cycler
# Copyright (C) 2026 NightSkyCycler authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
# You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
# <https://www.gnu.org/licenses/>.

"""Night Sky Cycler Sky Importer: double-click this file (see README.txt).

It first lists every night sky it finds (nothing is written), then asks whether to import them.
Command line: py import_skies.py [list=1] [key=value ...] does the same without questions.
"""
import os
import sys
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def run(args):
    """-> True when import_skies finished without an error"""
    import import_skies
    sys.argv = [os.path.join(HERE, "import_skies.py")] + args
    try:
        import_skies.main()
        return True
    except SystemExit as ex:              # a problem the user can fix: import_skies says which
        if ex.code:
            print(ex.code)
        return not ex.code
    except Exception:
        traceback.print_exc()
        return False
    finally:
        sys.stdout.flush()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("list=")]
    print("Looking for night sky mods (nothing is written yet) ...\n", flush=True)
    if not run(args + ["list=1"]):
        return
    print("\nThis is the list of skies found. Importing them can take 5 to 30 minutes.")
    if input("Import them now? Type y and press Enter (anything else = no): ").strip().lower() not in ("y", "yes"):
        print("Nothing was imported.")
        return
    print("\nImporting ...", flush=True)
    print("\nDone." if run(args) else "\nThe import did not finish: see the message above.")


if __name__ == "__main__":
    try:
        main()
    finally:
        input("\nPress Enter to close this window.")
