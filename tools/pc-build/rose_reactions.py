"""Author Rosé's reactions from a local Scout pack. Run with Python 3 and NumPy."""
import copy
import json
from pathlib import Path
import sys
import zipfile
import numpy as np


def rotate(q, degrees):
    # Head local X tilts, Y turns, Z nods. glTF stores xyzw.
    for axis, angle in enumerate(degrees[::-1]):
        half = np.radians(angle) / 2
        v = np.eye(3)[axis] * np.sin(half)
        w = np.cos(half)
        q = np.r_[w*q[:3] + q[3]*v + np.cross(q[:3], v), q[3]*w - q[:3]@v]
    return q / np.linalg.norm(q)


# Time in authored 30 Hz frames. Ease into a held expression after the main beat.
poses = {
    "dry": [(10,-11,3,-9),(22,-9,3,-8),(35,-4,1,-5)],
    "doubt": [(9,2,-15,13),(20,-6,-11,14),(38,-3,-6,8)],
    "ledger": [(12,18,5,4),(26,17,-4,3),(41,3,0,1)],
    "stern": [(8,6,11,0),(16,4,-11,0),(25,5,5,0),(38,4,0,0)],
    "warm": [(12,7,-6,-9),(22,1,-4,-10),(42,1,0,-6)],
    "shy": [(10,3,0,5),(23,10,21,9),(39,6,13,6)],
    "nod": [(9,13,0,0),(17,-4,0,1),(29,0,0,0)],
}


def build(source, target):
    with zipfile.ZipFile(source) as pack:
        files = {key: pack.read(key) for key in pack.namelist()}
    model = json.loads(files['chara/expedition.gltf'])
    meta = json.loads(files['chara/expedition.game.json'])
    profile = json.loads(files['gameplay/chara/expedition.character.json'])
    data = bytearray(files['chara/expedition.bin'])
    assert model['nodes'][52]['name'] == 'jnt18_1' and len(model['animations']) == 6
    commands = profile['profiles']['info']['commands']
    animation = meta['resources']['animations'][0]

    def accessor(values, kind):
        values = np.asarray(values, dtype='<f4')
        data.extend(bytes(-len(data) % 4))
        view = len(model['bufferViews'])
        model['bufferViews'].append(dict(buffer=0, byteOffset=len(data), byteLength=values.nbytes))
        data.extend(values.tobytes())
        entry = dict(bufferView=view, componentType=5126, count=len(values), type=kind)
        if kind == 'SCALAR':
            entry.update(min=[float(values[0])], max=[float(values[-1])])
        model['accessors'].append(entry)
        return len(model['accessors']) - 1

    for name, beats in poses.items():
        clip = copy.deepcopy(model['animations'][0])
        clip['name'] = name
        channel = next(c for c in clip['channels'] if c['target'] == dict(node=52, path='rotation'))
        sampler = clip['samplers'][channel['sampler']]
        out = model['accessors'][sampler['output']]
        offset = model['bufferViews'][out['bufferView']]['byteOffset'] + out.get('byteOffset', 0)
        q = np.frombuffer(data, '<f4', 4, offset).astype(float)
        keys = [q]
        previous = np.zeros(3)
        for frame, *angles in beats:
            start = len(keys)-1
            for i in range(start+1, frame+1):
                t = (i-start)/(frame-start)
                keys.append(rotate(q, previous+(np.array(angles)-previous)*t*t*(3-2*t)))
            previous = np.array(angles)
        sampler['input'] = accessor(np.arange(len(keys))/30, 'SCALAR')
        sampler['output'] = accessor(keys, 'VEC4')
        animation['variants'][0]['animations'].append(len(model['animations']))
        animation['actions'].append(dict(name=name, duration=len(keys)-1, channels=[]))
        model['animations'].append(clip)
        profile['game_names'][name] = dict(type='string', value=name)
        commands.insert(-2, dict(command='KEY', args=[dict(type='string',value=name),dict(type='float',value=0.2)]))

    # Keep the face on the character's writable animation texture.
    del model['materials'][27]['pbrMetallicRoughness']['baseColorTexture']
    script = meta['resources']['texture_sets'][0]['document']['entries'][-1]['script']
    def track(name, sequence, mouth=False):
        script.append(dict(command='TEX_ANIME',args=[dict(text=name),dict(number=0)]))
        for i, (row, delay) in enumerate(sequence):
            block = copy.deepcopy(script[21:27] if mouth else script[1:7])
            block[0]['args'][1]['text'] = 'beat'+str(i)
            block[1]['args'][2]['number'] = row
            block[4]['args'][0]['number'] = delay
            script.extend(block)
        script.append(dict(command='TEX_ANIME_END',args=[]))
    track('rest', [(0,100),(40,2),(80,2),(40,1)])
    track('flat', [(40,30),(80,5),(40,8),(0,-1)])
    track('soft', [(0,7),(40,2),(80,12),(40,2),(0,-1)])
    track('read', [(40,44),(80,2),(0,-1)])
    track('quiet', [(120,-1)], True)
    track('speak', [(145,4),(170,3),(145,3),(120,4),(145,5),(120,7),(145,4),(170,3),(145,4),(120,-1)], True)
    model['buffers'][0]['byteLength'] = len(data)
    files['chara/expedition.bin'] = data
    for path, obj in [('chara/expedition.gltf',model),('chara/expedition.game.json',meta),
                      ('gameplay/chara/expedition.character.json',profile)]:
        files[path] = json.dumps(obj).encode()
    with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_STORED) as pack:
        for path, content in files.items():
            pack.writestr(path,content)


if __name__ == '__main__':
    build(Path(sys.argv[1]), Path(sys.argv[2]))
