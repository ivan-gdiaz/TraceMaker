#!/usr/bin/env python3
"""Exact pad-centre microvia fallback with a 0.35 mm through minimum.

Synthetic four-layer BGA escapes, mirrored F/In1 and B/In2. Opposite-side pads
block through vias; outer tracks are disabled so escape must use the exact pad.
No fabrication rule is weakened to allow a 0.25 mm through via.
"""
import json
import pathlib
import re
import subprocess
import sys
import uuid

def uid():
    return str(uuid.uuid4())

def fixture(folder, outer, blocked=True, allow=True, disallow=""):
    folder.mkdir(parents=True, exist_ok=True)
    other = "F.Cu" if outer == "B.Cu" else "B.Cu"
    items = []
    for x, ref in [(5.007, "U1"), (8.007, "U2")]:
        pads = []
        for ix in [-1, 0, 1]:
            for iy in [-1, 0, 1]:
                signal = ix == iy == 0
                n = '"SIG"' if signal else '""'
                pads.append(f'(pad "{ix+1}{iy+1}" smd circle (at {ix*.5} {iy*.5}) (size .25 .25) (layers "{outer}") (net {n}) (uuid "{uid()}"))')
        items.append(f'(footprint "BGA_TEST" (layer "{outer}") (at {x} 5.011) (property "Reference" "{ref}" (at 0 0) (layer "F.Fab")) (uuid "{uid()}") {" ".join(pads)})')
        if blocked:
            items.append(f'(footprint "THROUGH_BLOCK" (layer "{other}") (at {x} 5.011) (property "Reference" "X{ref}" (at 0 0) (layer "F.Fab")) (uuid "{uid()}") (pad "1" smd circle (at 0 0) (size .4 .4) (layers "{other}") (net "") (uuid "{uid()}")))')
    for a,b in [((2,2),(11,2)),((11,2),(11,8)),((11,8),(2,8)),((2,8),(2,2))]:
        items.append(f'(gr_line (start {a[0]} {a[1]}) (end {b[0]} {b[1]}) (stroke (width .05) (type default)) (layer "Edge.Cuts") (uuid "{uid()}"))')
    pcb=folder/'in.kicad_pcb'
    pcb.write_text('(kicad_pcb (version 20260206) (generator "microvia_in_pad_test") (general (thickness .8)) (paper "A4") (layers (0 "F.Cu" signal) (4 "In1.Cu" signal) (6 "In2.Cu" signal) (2 "B.Cu" signal) (44 "Edge.Cuts" user) (36 "F.Fab" user)) (setup (pad_to_mask_clearance 0))\n'+ '\n'.join(items)+')\n')
    cls={"name":"Default","priority":2147483647,"clearance":.075,"track_width":.1,"via_diameter":.35,"via_drill":.1,"microvia_diameter":.25,"microvia_drill":.1}
    rules={"min_clearance":.075,"min_track_width":.075,"min_via_diameter":.35,"min_via_annular_width":.075,"min_through_hole_diameter":.1,"min_microvia_diameter":.25,"min_microvia_drill":.1,"min_hole_clearance":.15,"min_hole_to_hole":.25,"min_copper_edge_clearance":.2,"allow_microvias":allow,"allow_blind_buried_vias":False}
    pcb.with_suffix('.kicad_pro').write_text(json.dumps({"board":{"design_settings":{"rules":rules}},"net_settings":{"classes":[cls],"netclass_patterns":[]}},indent=2))
    pcb.with_suffix('.kicad_dru').write_text('(version 1)\n'+(f'(rule "Type veto" (constraint disallow {disallow}))\n'if disallow else ''))
    return pcb

def run(tm, work, name, outer, blocked=True, enabled=True, allow=True, veto=""):
    folder=work/name;src=fixture(folder,outer,blocked,allow,veto)
    cmd=[str(tm),"route",str(src),"-o",str(folder/'out.kicad_pcb'),"--json",str(folder/'route.json'),"--via-in-pad","--no-tracks-on","F.Cu,B.Cu","--pitch-um","50","--work","1000000","--time","30","--variants","1","--threads","1","--repair","off","--no-rescue","--no-refill-repair","--no-kb","--no-why-open"]
    if enabled:cmd.append('--micro-vias')
    (folder/'command.json').write_text(json.dumps(cmd,indent=2))
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=60)
    (folder/'route.log').write_text(r.stdout+'\n'+r.stderr)
    assert r.returncode in (0,3),(name,r.returncode,r.stderr)
    s=json.loads((folder/'route.json').read_text());raw=(folder/'out.kicad_pcb').read_text()
    vias=[]
    for match in re.finditer(r'\(via\b',raw):
        level=0;end=match.start()
        for end in range(match.start(),len(raw)):
            if raw[end]=='(':level+=1
            elif raw[end]==')':level-=1
            if level==0:break
        item=raw[match.start():end+1]
        size=float(re.search(r'\(size\s+([\d.]+)',item).group(1));drill=float(re.search(r'\(drill\s+([\d.]+)',item).group(1));micro=bool(re.match(r'\(via\s+micro\b',item));span=re.search(r'\(layers\s+"([^"]+)"\s+"([^"]+)"',item).groups()
        vias.append({'micro':micro,'size':size,'drill':drill,'span':span})
        assert micro or size>=.35,(name,'undersized through via',item)
        if micro:
            assert abs(size-.25)<1e-8 and abs(drill-.1)<1e-8,(name,item)
            assert set(span)in[{'F.Cu','In1.Cu'},{'B.Cu','In2.Cu'}],(name,'buried/invalid span',item)
    expected=not blocked or(enabled and allow and veto!='micro_via')
    assert (s['open']==0)==expected,(name,s.get('failures'),s['open'],expected)
    if expected:
        assert len(vias)==2,(name,vias)
        assert all(v['micro']==blocked for v in vias),(name,vias)
    else:assert not vias,(name,vias)
    return {'case':name,'open':s['open'],'vias':vias}

def main():
    tm=pathlib.Path(sys.argv[1]).resolve();work=pathlib.Path(sys.argv[2]).resolve();work.mkdir(parents=True,exist_ok=True)
    results=[]
    for outer,label in [('B.Cu','back'),('F.Cu','front')]:
        results.append(run(tm,work,label+'-micro',outer))
        results.append(run(tm,work,label+'-disabled',outer,enabled=False))
        results.append(run(tm,work,label+'-board-veto',outer,allow=False))
        results.append(run(tm,work,label+'-type-veto',outer,veto='micro_via'))
        results.append(run(tm,work,label+'-through-veto',outer,veto='through_via'))
        results.append(run(tm,work,label+'-through',outer,blocked=False))
    (work/'summary.json').write_text(json.dumps(results,indent=2)+'\n');print(json.dumps(results,indent=2))

if __name__=='__main__':main()
