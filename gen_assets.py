#!/usr/bin/env python3
# SMS read-only assets: the key hints and the letters of each digit key (the
# same as in the UV-32's TEXT app).
#
#   ./gen_assets.py sms_assets.bin sms_assets.h
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "sdk"))
from app_assets import Assets

a = Assets("SMS")
a.table("T_TAPS", [" 0", ".,?!-/1@", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6",
                   "PQRS7", "TUV8", "WXYZ9"])
a.table("T_HINT", ["0-9 WRITE    MENU SEND",
                   "F DELETE     * SEND PING",
                   "UP/DOWN MESSAGES   EXIT"])
a.main()
