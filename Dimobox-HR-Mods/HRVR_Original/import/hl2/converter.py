"""Import the weapon set from the user's local HL2 game data, offline."""
import io
import os
from pathlib import Path
import sys
import wave

# These are small, per-bone matrices. No large BLAS thread pool is needed.
os.environ["OPENBLAS_NUM_THREADS"] = "1"

from convert import MODELS, convert, validate
from sounds import sources
from vpk import VPK, ensure


def convert_set(game, output):
    models = VPK(game / "hl2_misc_dir.vpk")
    textures = VPK(game / "hl2_textures_dir.vpk")
    audio = VPK(game / "hl2_sound_misc_dir.vpk")
    # Validate the entire set before writing to the launcher's staging area.
    # File names are constants and never come from the VPKs.
    files = {}
    for key in MODELS:
        mesh, anim, _ = convert(key, models, textures)
        validate(mesh, anim)
        files[key + ".hvm"] = mesh
        files[key + ".hva"] = anim
        for event, src in zip(("fire", "reload"), sources[key]):
            if not src:
                continue
            data = audio.read("sound/weapons/" + src + ".wav")
            with wave.open(io.BytesIO(data), "rb") as wav:
                ensure(wav.getsampwidth() in (1, 2) and wav.getnchannels() in (1, 2)
                       and wav.getnframes() > 0, "Invalid local cue for " + key)
            files[key + "_" + event + ".wav"] = data
    output.mkdir(parents=True, exist_ok=True)
    if any((output / name).exists() for name in files):
        raise FileExistsError("Use a fresh staging directory for weapon conversion")
    for name, data in files.items():
        with (output / name).open("xb") as file:
            file.write(data)
    print(f"Converted {len(MODELS)} models, {len(MODELS)} animations and "
          f"{len(files) - 2*len(MODELS)} sound cues.")


# Cue slots match mods::Cue. Local files only, no game audio in the installer.
def vr_audio(root, output):
    import struct
    directory=root.parent/'hl2'/'hl2_sound_misc_dir.vpk'
    vpk=VPK(directory) if directory.exists() else None
    cues={
        1:['pistol/Pistol_MagRelease_DAv01r01','pistol/Pistol_MagPickup_DAv01r01',
           'pistol/Pistol_MagInsert_DAv01r01','pistol/Pistol_SlidePulled_DAv01',
           'pistol/Pistol_SlideReleased_DAv01','pistol/Pistol_MagDrop_DAv01r01a','pistol/pistol_empty'],
        2:['357/357_CylinderRelease_DAv01','357/357_AmmoGrab_DAv01','357/357_reload3',
           None,'357/357_reload4'],
        3:['pistol/pistol_clip_release',None,'pistol/pistol_clip_insert'],
        4:['ar2/ar2_reload_rotate',None,'ar2/ar2_reload_push',None,None,None,'ar2/ar2_empty'],
        5:[None,'shotgun/shotgun_reload_AmmoGrab_DAv03a','shotgun/shotgun_reload_Insert_DAv03a',
           'shotgun/shotgun_reload_pump-out_DAv03a','shotgun/shotgun_reload_pump-in_DAv03a'],
        6:[None,'crossbow/bolt_load1','crossbow/bolt_load2'],
        7:[None,'RPG/RPG_AmmoGrab_DAv01a','RPG/RPG_AmmoInsert_DAv01a']
    }
    clips=[]
    for gun, row in cues.items():
        for event, path in enumerate(row):
            if not path:continue
            key='sound/weapons/'+path+'.wav'
            if (root/key).is_file():
                data=(root/key).read_bytes()
            elif vpk and key.lower() in vpk.files:
                data=vpk.read(key.lower())
            else:continue
            with wave.open(io.BytesIO(data),'rb') as wav:
                ensure(wav.getsampwidth() in (1,2) and wav.getnchannels() in (1,2)
                       and 0<wav.getnframes() and len(data)<=2**20,'Invalid VR audio')
            clips.append(struct.pack('<III',gun,event,len(data))+data)
    ensure(len(clips)>=6,'Missing VR action sounds')
    with output.open('xb') as f:
        f.write(b'HRS1'+struct.pack('<I',len(clips))+b''.join(clips))
    print(len(clips),'VR action sounds')

if __name__ == "__main__":
    if len(sys.argv)==4 and sys.argv[1]=='--vr-audio':
        vr_audio(Path(sys.argv[2]),Path(sys.argv[3]))
        sys.exit(0)
    if len(sys.argv)==4 and sys.argv[1]=='--vr':
        from vr_rigs import build
        build(Path(sys.argv[2]), Path(sys.argv[3]))
        sys.exit(0)
    if len(sys.argv) != 3:
        sys.exit('Usage: converter.exe "<Half-Life 2/hl2>" "<staging folder>"')
    try:
        convert_set(Path(sys.argv[1]), Path(sys.argv[2]))
    except Exception as error:
        sys.exit(f"HL2 import failed ({type(error).__name__}): {error}")
