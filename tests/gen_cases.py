#!/usr/bin/env python3
"""Generate WLD test cases covering every WASM command, including malformed
input.  Writes tNNN.WLD files into the directory given as argv[1]."""
import os, sys, random

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
cases = []
def case(s): cases.append(s)

# ---- planet / terrain / palette / lights ---------------------------------
case("planet 1.5 3 100 200 300 400\nplanet2 1 2 3 4 0.25 6\nplanet3 7 8 9 10 11\n")
case("planet -2.75 0 -1 -2\n")                       # short line, frame reuse
case("planet 0.333333 12 1 2 3 4\nterrain 5 0.5 0.125 7 8\n")
case("terrain 1 2.5\nnow 123 45\nlight 1,2,3 4\nambient 9\nshadedist 0\n")
case("shadedist 77\nlight 10,20,30\nambient\nnow 5\n")
case("palette_grp day BROW0FDA BROW0FDU BROW0FNI 12\npalette_grp night 1 2 3 4\npalette_grp bogus XX YY ZZ WW\npalette_misc ALLWHT BLACK 99 nope\n")
case("palette_grp dusk\npalette_grp ir BLACK\n")
# ---- views / windows / start -----------------------------------------------
case("window 1,2,3,4,5,6,0,7\nwindow 9,9,9,9,9,9,3\nwindow 1,1,1,1,1,1,9,1\nview 3 4\nstart 1,2,3 4.5,5.5,6.5 0\n")
case("window 5,6\nwindow 1,2,3,4,5,6,7,8\n")
# ---- music / luma / animsound / hidden_text / supscreen ---------------------
case("music TRACK10\nluma FOG\nanimsound BET1001S\nmusic nothere\nluma ^ind\nanimsound\n")
case('hidden_text "Hello world text that is long"\nhidden_text noquote\nhidden_text "short"\nsupscreen SOMESCREENNAMEISLONG\nsupscreen x\n')
# ---- bitmaps / polyoffset / maps / block_xform / rep -----------------------
case("3dbitmap_prj A9BLAH01\n3dbitmap_prj 42\n3dbitmap_prj nosuch\n3dbitmap_idlist 1 2\n3dbitmap_idlist\n3dbitmap_sec 3 45.5\n3dbitmap_sec 4\n3dbitmap_enable 5 6\n")
case("frame_prj MON_01 opaque always\nframe_prj 17 glass int_3\nframe_prj zz badfill badflag\nframe_prj MON_02 xparent ext_7\n")
case("polyoffset 1,2,3\npolyoffset -5\nhorizon_map 10,20\nhorizon_map\nground_map 1,2, A9BLAH01\nsky_map 3,4, 77\nground_map 5,6,\nsky_map 1,1, nosuch\n")
case("block_xform 1.5,2,3 0.5,0.25,-0.125 100,200,300\nblock_xform 2,2\nrep\nendrep\nrepeat\n")
case("anim_2d 1 2 ALTMKR1 ALTMKR16 bogus ALTTOP\nanim_2d 3 4\nanim_2d 5 6 nosuch\ncamo 1 2\ncamo 7\n")
# ---- objects ---------------------------------------------------------------
objs = ("object a1=AA1BLADE 1,1,1 0,0,0 0,0,0 0 rotator world\n"
        "object a2=AA1LWING 2,2,2 0.5,0.25,0.125 10,20,30 3 hidden a1\n"
        "object a3=NOTAGEO 1,1,1 0,0,0 1,2,3 1 flame fixed\n"
        "object AA1RRTER 1,1,1 0,0,0 0,0,0 0 none world\n"
        "multiobject m1=AA1RWING 1.5,1,1 90,45,10 -5,-6,-7 2 expendable a2\n")
case(objs + "set_collision cylinder\nobject a4=AA1WINSH 1,1,1 0,0,0 0,0,0 0 mirage\ncollision a1 sphere\ncollision nosuch ground\ncollision a2 badfn\nset_collision bogus\n")
case(objs + "position a1 1,2,3\nposition nosuch 4,5,6\nrotate a2 1.5,2.5,3.5\nrotate zz 1,2,3\nobjloc a1 hd\nobjloc a2 xx\nobjloc qq ll\n")
case(objs + "scrounge a1\nscrounge zz\nthing a2\nthing qq\neyeobj a3\neyeobj ww\nlightobj a1\nlightobj nope\n")
case(objs + "xplode a1 5 6\nxplode null 2 99\nxplode zz\nbooyowthing a2 7\nbooyowthing zz\nhdpof a1\nctpof a2\nrtpof a3\nltpof zz\nrapof a1\nlapof a1\nrjpof a1\nljpof a1\n")
case(objs + "gamepiece a1 mw2mech\ngamepiece a2 mw2tank\ngamepiece a3 BWDTABLE\ngamepiece zz bogus\ngamepiece a1 null\n")
case(objs + "navpoint 1,2,3 4.5 1 2 3 4 5 ALL \"Nav Alpha\"\nnavpoint 10,20,30 1 0 0 0 0 0 . \"012345678901234567890123456789\"\nnavpoint 1,2,3\nnavobject 1 a1 2 BEGIN;DESTROY\nnavobject 2 zz 3 .\nnavobject 3 a2 4 BOGUS\n")
case(objs + "task spinner 5 a1;1,2,3\ntask animator 7 a2;x\ntask bogus 1 a3;\ntask path 2 a1\n")
case(objs + "animfile AEROANIM\ntask animator 1 a1;p\ntask animator 2 a2;q\nanimfile BATTANIM\ntask animator 3 a1;r\nanimfile AEROANIM\n")
case(objs + "mangle_on\nobject a1=AA1BLADE 1,1,1 0,0,0 0,0,0 0 none world\nposition a1 1,1,1\nmangle_off\nposition a1 2,2,2\nmangle_on\nmangle_on\nthing a1\n")
# ---- blocks / gamethings ---------------------------------------------------
case(objs + "block 1,2,3 4,5,6\ngamething a1 5 a2 ALL 1 \"first\" \"second\" chunky\ngamething a2 6 . . 0 \"x\" target\nelseblock\ngamething a3 7 a1 . 0\ngamething a1 8 . . 0\nelseblock\ngamething a2 9 . . 0\nendblock\n")
case(objs + "gamething a1 1 . . 0\nblock 0,0,0 0,0,0\ngamething zz 2 yy BEGIN;END 1 \"q\" nevertarget\ngamething a2 3 a3 DESTROY 1 \"a\" \"b\" alwaystarget\nendblock\nendblock\nelseblock\n")
case(objs + "block 1,1,1 2,2,2\nblock 3,3,3 4,4,4\ngamething a1 1 . . 0\nendblock\ngamething a2 2 . . 0\nendblock\n")
# ---- includes / tables -----------------------------------------------------
case("include formatns\ninclude FORMATNS.BWD\ninclude nosuchfl\ninclude ^\nscenario_table\nBET2STAR\nfoo.wld\n\nend\ninclude ^\n")
case("gp_chassis_table\n0 AEROA\n1 AATERRA\n3 nosuch\nend\ngp_chassis_table\nend\n")
case("scenario_table\nonly\n")
# ---- alliance / star / gp_spec / mission -----------------------------------
mission_hdr = ("alliance\n  FC\n  Draconis\n  VeryLongAllianceNameX\nend\n"
               "star\n en00star FC mad1form Enemy\n en01star Draconis f2 friendly\n en02star Nobody f3 nonsense\nend\n")
case(mission_hdr + "gp_spec cauldron CAU00STD 0 leader remote ALL 1 2 3 4 5 6 7 8 \"ccc\" \"ddd\" nevertarget\n"
     "gp_spec AEROA ANI00STD 2 follower internal . 0 0 0 0 0 0 0 0 \"x\"\n"
     "gp_spec nosuch nomek 20 bogus bogus BEGIN 9 9 \"y\" alwaystarget\n"
     "gp_spec AATERRA ARO00STD 1 LEADER USER . 1 1 1 1 1 1 1 1 \"z\" \"w\" notarget\n")
case(mission_hdr + "mission en00star -1 gene001\n"
     "  0 Begin Hidden dem1st01 (Initial) -1 None Mandatory None \"\"\n"
     "  1 Wait Visible Null (C 1) 1 Primary Mandatory None \"Destroy enemy 'Mechs\"\n"
     "  2 Goto Visible en01star_3 (F en01star 2) 5 7 8 Secondary Optional gene002 \"Text two\"\n"
     "  3 Destroy Hidden AEROA (S 4) 0 Tertiary Never none \"x\"\n"
     "  4 Bogus Zz nothing (Never) 0 Bad Wrong none \"y\"\n"
     "end\n")
case(mission_hdr + "mission en01star 30 none\n"
     "  0 Begin Hidden Null (table) -1 None Mandatory None \"\"\n"
     "  table and\n    C 1\n    F en00star 2\n    S 3\n    I\n    X\n  endtable\n"
     "  1 Wait Visible Null (table) 1 Primary Mandatory None \"t\"\n"
     "  5 End Visible Null (Initial) 1 Primary Mandatory None \"t\"\n"
     "end\n")
case(mission_hdr + "mission nostar 1 gene003\n 0 Begin Hidden Null (Initial)\nend\nmission en00star\nend\n")
case("alliance\na\nb\nc\nd\ne\nf\ng\nh\ni\nj\nend\nstar\n" + "".join(" s%d a f e\n" % i for i in range(18)) + "end\n")
case("orders_begin\nline one of orders\n   second line\norders_end\naffiliation 5\nplanet_desc_begin 7\nSome planet text\nmore\nplanet_desc_end\nsdesc 1 2 3 2 alpha beta\nsdesc 4 5 6 0\n")
case("path p1\n1 2 3 4 5 6 7.5\n-1 -2 -3 -4 -5 -6 -90\nend\nformation f1\n1 2 0.5\n3 4 1.25\nend\nformation f2\n" + "".join("%d %d %f\n" % (i, -i, i * 0.1) for i in range(8)) + "end\n")
case("formation averyveryverylongformationname\n1 2 3\nend\npath\nend\n")
# ---- odd lines ------------------------------------------------------------
case("   # comment only\n\n\t\nPLANET 2.5 1 2 3 4 5\nPlanet3 1 2 3 4 5 * star comment\nunknownthing 1 2\nlight 1,2,3 4 # trailing\n")
case("x" * 300 + "\nplanet 1 2 3 4 5 6\n")
# ---- campaign blocks (Mercenaries) ------------------------------------------
case("campaign_begin\n campaign 3 year 3057 month Mar\n mission MISSIONONE skip SKIPME newsflic NF1 contractflic CF1\n"
     " newsbmp NB1 starmap SM1 animflic AF1 successpay 1000 failpay -50 score 7 upkeep 12 targetpay 5 bonuspay 6 bountypay 8\n"
     " mechlist_begin Atlas 1 2 Hunchback 3 4 mechlist_end\n weaponlist_begin LRM20 1 2 PPC 3 4 weaponlist_end\n"
     " ammolist_begin LRM20 1 2 3 ammolist_end\n pilotlist_begin Bob Alice pilotlist_end\n techlist_begin T1 T2 techlist_end\n"
     " salvagemechs_begin Locust 1 2 3 salvagemechs_end\n salvageweapons_begin MLas 1 2 3 SRM4_ammo 4 5 6 salvageweapons_end\n"
     " equipment_begin engine 1 2 3 4 heatsink 5 doubleheatsink 6 case 1 masc 2 bogus equipment_end\n"
     " failmissionlist_begin F1 F2 failmissionlist_end successmissionlist_begin S1 successmissionlist_end\n"
     "news_begin\nNews line one\nNews line two\nnews_end\ncontract_begin\nContract text\ncontract_end\n"
     "campaign_end\n")
case('pilot_begin\n name "Bob Smith" chassis Atlas config ATL00STD wage 40000 gunnery 3 rubberband_range 4 sleep_range 5\n'
     ' target_range 6 pilot_skill 7 mech_affil 8 personality 9 voice_id 10\ndossier_begin\nHe is a pilot.\nYes.\ndossier_end\npilot_end\n'
     'tech_begin\n name Tina chassis X config Y wage 12 gunnery 1\ndossier_begin\nTech one\ndossier_end\ndossier_begin\nTech two\ndossier_end\ntech_end\n'
     'light_begin position 1 2 3 radius 400 light_end\n')
case("weather_begin\n type snow random_percentage 50 random_min 1 2 3 random_max 4 5 6 parsec 7 velocity 8 9 10\n"
     " color 1 color 2 colorscale 10 5\n patch_begin 2 type rain placement viewer position 1 2 3 color 4 colorscale 3 1\n"
     "  death distance lifetime 5 distance 2.5 colordef volume distancetype z volume_max 1 2 3 volume_min 4 5 6 shape line\n"
     "  random_percentage 9 random_min 1 1 1 random_max 2 2 2 parsec 3 velocity 4 4 4\n patch_end\n patch_begin 8 patch_end\n"
     "weather_end\n")
case("weather_begin\n patch_begin 9\nweather_end\n")
case("pilot_begin\n name WayTooLongPilotNameThatExceedsTheLimitOfThirtyTwo\npilot_end\nlight_begin bogus 1 light_end\n")

# random well-formed fuzz: every keyword with a complete, correctly formatted
# argument list (random values)
random.seed(1234)
def I(): return str(random.choice([random.randint(-100000, 100000), random.randint(-10, 10), 0, -1, 65535, -32768]))
def F(): return random.choice(["%.3f" % random.uniform(-500, 500), "%.6f" % random.uniform(-2, 2), "0", "1", "-1", "0.5", "1e2", "3."])
templates = [
    lambda: "planet %s %s %s %s %s %s" % (F(), I(), I(), I(), I(), I()),
    lambda: "planet2 %s %s %s %s %s %s" % (I(), I(), I(), I(), F(), I()),
    lambda: "planet3 %s %s %s %s %s" % (I(), I(), I(), I(), I()),
    lambda: "terrain %s %s %s %s %s" % (I(), F(), F(), I(), I()),
    lambda: "now %s %s" % (I(), I()),
    lambda: "light %s,%s,%s %s" % (I(), I(), I(), I()),
    lambda: "ambient %s" % I(),
    lambda: "shadedist %s" % I(),
    lambda: "window %s,%s,%s,%s,%s,%s,%d,%s" % (I(), I(), I(), I(), I(), I(), random.randint(-1, 9), I()),
    lambda: "view %s %s" % (I(), I()),
    lambda: "polyoffset %s,%s,%s" % (I(), I(), I()),
    lambda: "horizon_map %s,%s" % (I(), I()),
    lambda: "3dbitmap_sec %s %s" % (I(), F()),
    lambda: "3dbitmap_idlist %s %s" % (I(), I()),
    lambda: "3dbitmap_enable %s %s" % (I(), I()),
    lambda: "block_xform %s,%s,%s %s,%s,%s %s, %s, %s" % tuple(F() for _ in range(9)),
    lambda: "camo %s %s" % (I(), I()),
    lambda: "affiliation %s" % I(),
    lambda: "sdesc %s %s %s 1 w%s" % (I(), I(), I(), random.randint(0, 99)),
    lambda: "rotate a1 %s,%s,%s" % (F(), F(), F()),
    lambda: "position a2 %s,%s,%s" % (I(), I(), I()),
    lambda: "start %s,%s,%s %s,%s,%s %s" % (I(), I(), I(), F(), F(), F(), F()),
    lambda: "object o%d=AA1BLADE %s,%s,%s %s,%s,%s %s,%s,%s %s none world" % ((random.randint(0, 999),) + tuple(F() for _ in range(9)) + (I(),)),
    lambda: "navpoint %s,%s,%s %s %s %s %s %s %s ALL \"n%s\"" % (I(), I(), I(), F(), I(), I(), I(), I(), I(), random.randint(0, 99)),
    lambda: "xplode a1 %s %s" % (I(), I()),
    lambda: "booyowthing a2 %s" % I(),
    lambda: "navobject %s a1 %s .", 
]
templates[-1] = lambda: "navobject %s a1 %s ." % (I(), I())
for n in range(30):
    lines = [objs]
    for k in range(20):
        lines.append(random.choice(templates)() + "\n")
    case("".join(lines))

# ---- file format edge cases ------------------------------------------------
case("PLANET\t1.5\t3 1 2 3 4\n\tLight 1,2,3 4\n" + "ambient 7" + "\x1a" + "ambient 9\n")
case("planet 1 2 3 4 5 6")                                   # no newline at EOF
case("hidden_text \"" + "a" * 270 + "\"\nambient 3\n")   # line longer than 255
case("campaign_begin campaign 1 year 2 campaign_end")         # token at EOF w/o newline
case("light_begin position 1 2 3 radius 4 light_end\n\nlight_begin radius 9 light_end")
case("include fixform\ninclude fixstar\ninclude fixstar.bwd\nformation local\n1 2 3\nend\n")
case("gp_chassis_table\n0 fixstar\n1 AEROA\nend\n")
# fixtures: compiled first, then included by the cases above
fixtures = {
    "FIXFORM": "formation fixf\n" + "".join("%d %d %d\n" % (i, i * 2, i) for i in range(8)) + "end\n",
    "FIXSTAR": "gp_spec cauldron CAU00STD 0 leader remote ALL 0 0 0 0 0 0 0 0 \"fix\"\n",
}
for n, c in fixtures.items():
    with open(os.path.join(out, n + ".WLD"), "w", newline="\r\n") as f:
        f.write(c)

for i, c in enumerate(cases):
    with open(os.path.join(out, "T%03d.WLD" % i), "w", newline="\r\n") as f:
        f.write(c)
print(len(cases))
