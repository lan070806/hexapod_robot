"""Build the F407 port with Arm GNU Toolchain. No device access."""
from pathlib import Path
import shutil
import subprocess
import argparse
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--enable-motion', action='store_true',
                    help='Compile output-enabled variant after board/joint calibration review')
args = parser.parse_args()
root = Path(__file__).resolve().parent
out = root / ('build-enabled' if args.enable_motion else 'build')
out.mkdir(exist_ok=True)
compiler = shutil.which('arm-none-eabi-gcc')
if compiler is None:
    compiler = str(Path('C:/Program Files (x86)/Arm GNU Toolchain arm-none-eabi/13.2 Rel1/bin/arm-none-eabi-gcc.exe'))
flags = ['-mcpu=cortex-m4', '-mthumb', '-std=gnu11', '-Os', '-g3',
         '-ffunction-sections', '-fdata-sections', '-Wall', '-Wextra', '-Werror',
         '-DHEXAPOD_F407=1', '-DSTM32F407xx', '-include', str(root/'compat/platform.h')]
if args.enable_motion:
    flags.append('-DBOARD_MOTION_ENABLED=1')
for folder in ['compat', '.', 'third_party/CMSIS/Core/Include',
               'third_party/CMSIS/Device/ST/STM32F4xx/Include', '../pico/Inc', 'third_party/tinyusb/src']:
    flags += ['-I', str(root/folder)]
sources = sorted((root/'../pico/Src').glob('*.c')) + [root/'../pico/hexapod_pico.c',
    root/'keyboard.c', root/'zp_serial.c', root/'platform.c', root/'servo_backend.c', root/'usb_console.c']
for name in ['tusb.c','common/tusb_fifo.c','device/usbd.c','class/cdc/cdc_device.c','portable/synopsys/dwc2/dcd_dwc2.c','portable/synopsys/dwc2/dwc2_common.c']:
    sources.append(root/'third_party/tinyusb/src'/name)
objects = []
for source in sources:
    obj = out/(source.stem+'.o')
    subprocess.run([compiler, *flags, '-c', str(source), '-o', str(obj)], check=True)
    objects.append(str(obj))
subprocess.run([compiler, '-mcpu=cortex-m4', '-mthumb', '-c', str(root/'startup.s'),
                '-o', str(out/'startup.o')], check=True)
elf = out/'hexapod_f407_zp.elf'
subprocess.run([compiler, '-mcpu=cortex-m4', '-mthumb', '-nostartfiles',
    '--specs=nosys.specs', '-T', str(root/'flash.ld'), '-Wl,--gc-sections',
    '-Wl,--print-memory-usage', '-Wl,-Map,'+str(out/'hexapod_f407_zp.map'),
    *objects, str(out/'startup.o'), '-lm', '-o', str(elf)], check=True)
objcopy = str(Path(compiler).with_name('arm-none-eabi-objcopy'+Path(compiler).suffix))
for fmt, suffix in [('ihex','.hex'),('binary','.bin')]:
    subprocess.run([objcopy, '-O', fmt, str(elf), str(elf.with_suffix(suffix))],check=True)
# Verify flash-write helpers execute from copied SRAM, where IWDG can be fed.
nm = str(Path(compiler).with_name('arm-none-eabi-nm' + Path(compiler).suffix))
symbols = subprocess.check_output([nm, str(elf)], text=True)
for name in ['flash_range_erase', 'flash_range_program', 'flash_ready', 'flash_unlock', 'watchdog_update']:
    match = re.search(r'^([0-9a-f]+) [tT] ' + name + r'$', symbols, re.MULTILINE)
    if not match or not 0x20000000 <= int(match.group(1), 16) < 0x20020000:
        raise RuntimeError('Flash helper is outside SRAM: ' + name)
print(elf)
