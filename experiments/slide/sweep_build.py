"""Make a private test module using the existing private Win64 build's compiler inputs."""
import json
import os
from pathlib import Path
import shutil
import subprocess
from prepare import ROOT, PROJECT, digest
from run import EDITOR

DEST=ROOT/'local/rebound-sim'
ENGINE=EDITOR.resolve().parents[2]/'Source'


def compiler_dir():
    """Use the active developer environment or the installed x64 MSVC tools."""
    if os.getenv("VCToolsInstallDir"):
        return Path(os.environ["VCToolsInstallDir"])/"bin/Hostx64/x64"
    if shutil.which("cl.exe"):
        return Path(shutil.which("cl.exe")).parent
    finder=Path(os.environ["ProgramFiles(x86)"])/"Microsoft Visual Studio/Installer/vswhere.exe"
    vs=Path(subprocess.check_output([str(finder),"-latest","-products","*","-requires",
        "Microsoft.VisualStudio.Component.VC.Tools.x86.x64","-property","installationPath"],text=True).strip())
    version=(vs/"VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt").read_text().strip()
    return vs/"VC/Tools/MSVC"/version/"bin/Hostx64/x64"


REL='Intermediate/Build/Win64/x64/UnrealEditor/Development/CarSim'
SUB='Source/CarSim/CarMovement.cpp'
DLL='Binaries/Win64/UnrealEditor-CarSim.dll'


def overlay(text,late=False):
    def change(before,after):
        nonlocal text
        if text.count(before)!=1:
            raise ValueError('Overlay anchor changed: '+before)
        text=text.replace(before,after)
    change('void UCarMovement::WriteDamperConditions(FJsonObject& Out) const\n{','''// Restricted to the isolated slide replay. Both switches default to stock.
static bool InFactorReplay()
{
    FString Test;
    return FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test) && Test==TEXT("slide_replay");
}
static float FrontReboundFactor()
{
    int32 Pct=100;
    if(!InFactorReplay() || !FParse::Value(FCommandLine::Get(),TEXT("LabFrontRebound="),Pct))return 1.f;
    return FMath::Clamp(Pct,60,140)/100.f;
}
static bool OmitRallyGrip()
{
    return InFactorReplay() && FParse::Param(FCommandLine::Get(),TEXT("LabNoRallyGrip"));
}

void UCarMovement::WriteDamperConditions(FJsonObject& Out) const
{
    if(InFactorReplay()){
        Out.SetNumberField(TEXT("lab_front_rebound"),FrontReboundFactor());
        Out.SetBoolField(TEXT("lab_no_rally_grip"),OmitRallyGrip());
    }''')
    change('    const bool bRally;', '''    const bool bRally;
    const float ReboundFactor=FrontReboundFactor();
    const bool bOmitRallyGrip=OmitRallyGrip();''')
    change('                Effective-=Config.SpringRate*Extra*Fraction/D;', '''                // Scale only negative front shaft velocity in the main damper,
                // before the tender spring, progressive stop and unilateral clamp.
                if(I<2 && V<0.f && ReboundFactor!=1.f)Effective*=ReboundFactor;
                Effective-=Config.SpringRate*Extra*Fraction/D;''')
    call='Balance.Apply(I<2,bRace,SurfaceScale[I],TireResponse[I],Handling.Model!=ERoadCar::Midnight);'
    change(call,'const float OriginalGrip=SurfaceScale[I]; '+call+' if(bOmitRallyGrip)SurfaceScale[I]=OriginalGrip;')
    if late:
        change('const bool bOmitRallyGrip=OmitRallyGrip();','''const bool bOmitRallyGrip=OmitRallyGrip();
    bool bAtReversal=false;''')
        change('        StepSeconds=Dt;', '''        StepSeconds=Dt;
        // CaptureStep increments the counter after contact forces.
        bAtReversal=PowerReading && PowerReading->PhysicsLog->Step>=291;''')
        change('if(I<2 && V<0.f && ReboundFactor!=1.f)', 'if(bAtReversal && I<2 && V<0.f && ReboundFactor!=1.f)')
        text=text.replace('if(bOmitRallyGrip)', 'if(bAtReversal && bOmitRallyGrip)')
        change('Out.SetBoolField(TEXT("lab_no_rally_grip"),OmitRallyGrip());',
               'Out.SetBoolField(TEXT("lab_no_rally_grip"),OmitRallyGrip()); Out.SetNumberField(TEXT("lab_start_step"),292);')
    return text


LATE=ROOT/'local/rebound-turn-sim'


def build(late=False):
    DEST=LATE if late else ROOT/'local/rebound-sim'
    msc=compiler_dir()
    src=PROJECT/REL
    dst=DEST/REL
    manifest=json.loads((PROJECT/'baseline.json').read_text())
    if digest(PROJECT/SUB)!=manifest['files'][SUB]:
        raise ValueError('Unexpected baseline movement code')
    DEST.mkdir(exist_ok=False)
    for name in ('Source','Config','Content','Build'):
        shutil.copytree(PROJECT/name,DEST/name)
    for rel in ('CarSim.uproject','baseline.json','Binaries/Win64/UnrealEditor.modules'):
        (DEST/rel).parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(PROJECT/rel,DEST/rel)
    dst.mkdir(parents=True)
    (DEST/SUB).write_text(overlay((PROJECT/SUB).read_text(encoding='utf8'),late),encoding='utf8')
    # Compile exactly one new object. Leave stock source, editor DLL, PCH and object cache untouched.
    for tool,name in [('cl.exe','CarMovement.cpp.obj.rsp'),('link.exe','UnrealEditor-CarSim.dll.rsp')]:
        flags=(src/name).read_text(encoding='utf-8-sig')
        for stem in (SUB,REL+'/CarMovement.cpp.', 'Binaries/Win64/UnrealEditor-CarSim.'):
            for sep in ('/','\\'):
                flags=flags.replace((PROJECT/stem).as_posix().replace('/',sep),
                                    (DEST/stem).as_posix().replace('/',sep))
        normalized=flags.replace('\\','/')
        for line in normalized.splitlines():
            if line.startswith(('/Fo','/OUT:','/PDB:','/sourceDependencies','/experimental:log')):
                if DEST.as_posix() not in line: raise ValueError('Output escaped isolated copy')
        if (dst/'CarMovement.cpp.obj').as_posix() not in normalized:
            raise ValueError('Missing test object')
        if tool=='link.exe' and (DEST/DLL).as_posix() not in normalized:
            raise ValueError('Missing private DLL output')
        (dst/name).write_text(flags,encoding='utf8')
        uba=ENGINE.parent/'Binaries/Win64/UnrealBuildAccelerator/x64/UbaCli.exe'
        argv=[str(uba),'-dir='+str(DEST/'Uba'),'-uniqueid','-workdir='+str(ENGINE),'local',
              str(msc/tool),'@'+str(dst/name)]
        with (DEST/(tool+'.log')).open('wb') as log:
            proc=subprocess.run(argv,cwd=ENGINE,
                                stdout=log,stderr=subprocess.STDOUT,timeout=360)
        if proc.returncode:
            raise RuntimeError((DEST/(tool+'.log')).read_text(errors='replace')[-1200:])
    info=dict(late=late,module=digest(DEST/DLL),original=digest(PROJECT/DLL),parent=digest(PROJECT/'baseline.json'),
              movement=digest(DEST/SUB),overlay=digest(DEST/'Source/CarSim/SlideReplay.cpp'),
              stock_movement=digest(PROJECT/SUB),revision=manifest['revision'])
    (DEST/'sweep.json').write_text(json.dumps(info,indent=2))
    print(info)


if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument('--late',action='store_true')
    build(parser.parse_args().late)
