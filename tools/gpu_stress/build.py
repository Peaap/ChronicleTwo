"""WSL only. Reuse the Windows-native Ninja toolchain, never replace game objects."""
from pathlib import Path
import subprocess as sp, shlex, shutil, sys, os
src=Path(__file__).resolve().parent
root=Path.home()/'ct-pre'
work=root/'gpu-stress'
work.mkdir(exist_ok=True)
dest=Path(sys.argv[1]).resolve()
os.chdir(root/'build')
cmds=sp.check_output(['ninja','-t','commands','darkchronicle'],text=True).splitlines()
link=next(c for c in cmds if ' -o darkchronicle-raster-build.exe ' in c).split(' && ')[1]
gfx=Path('tools/kazarov/src/cpp/gfx')
(work/gfx).mkdir(parents=True,exist_ok=True)
for name in ['renderer','resources','memory']:
    shutil.copyfile(root/'src'/gfx/(name+'.cpp'),work/gfx/(name+'.cpp'))
# Isolate diagnostic changes and the original clear implementation in the test executable.
sp.run(['git','apply','--whitespace=nowarn',str(src/'diagnostics.patch')],cwd=work,check=True)
f=work/gfx/'resources.cpp'
s=f.read_text()
assert s.count('if (init == TextureInit::ZeroFilled)')==1
f.write_text(s.replace('if (init == TextureInit::ZeroFilled)', '''if (!std::getenv("CT_STRESS_NEW")) {
            ClearImage(UploadCommands(), texture.image, VkClearColorValue{});
        } else if (init == TextureInit::ZeroFilled)'''))
for name in ['renderer','resources','memory','main']:
    source=root/'src'/('game/src/main.cpp' if name=='main' else gfx/(name+'.cpp'))
    cc=next(shlex.split(c) for c in cmds if ' -c '+str(source) in c)
    obj=cc[cc.index('-o')+1]
    assert obj in link
    new=str(work/(name+'.obj'))
    replacement=src/'stress.cpp' if name=='main' else work/gfx/(name+'.cpp')
    print('Compiling',name,flush=True)
    sp.run([arg.replace(obj,new).replace(str(source),str(replacement)) for arg in cc],check=True)
    link=link.replace(obj,new)
print('Linking ct_gpu_stress',flush=True)
sp.run(shlex.split(link.replace('darkchronicle-raster-build.exe',str(work/'stress.exe'))),check=True)
shutil.copyfile(work/'stress.exe',dest/'ct_gpu_stress.exe')
