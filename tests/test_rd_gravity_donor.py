"""Audit the authenticated donor's vertical accumulator in its original units.

These are two bounded 68000 blocks, not a Genesis timing or full physics
emulator. Do not apply the constant per GBA tick until native tick cadence,
units, and the rest of the original contact branches have been established.
"""
import hashlib
import os
from pathlib import Path
import random
import unittest
from rd_native_cpu import CPU, signed

SHA = 'bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
ROM = os.environ.get('RD_ROM') or os.environ.get('RACE_DRIVIN_ROM')
BASE = 0xff9000


@unittest.skipUnless(ROM, 'original Race Drivin donor required')
class OriginalVerticalAccumulator(unittest.TestCase):
    def test_native_signed_acceleration_and_position(self):
        rom = Path(ROM).read_bytes()
        self.assertEqual(hashlib.sha256(rom).hexdigest(), SHA)
        rng = random.Random(0x6bda6)
        values = [-32768, -32760, -21, -20, -1, 0, 1, 32747, 32748, 32760, 32767]
        # Boundary cases and random signed states exercise both cosine branches
        # and source word/long wraparound; each block executes donor opcodes.
        cases = [(v, pitch, cosine, y) for v in values for pitch in (-32768, 0, 32767)
                 for cosine in (-16384, 0, 16384) for y in (-(1<<31), 0, (1<<31)-1)]
        cases += [(rng.randint(-32768,32767), rng.randint(-32768,32767),
                   rng.randint(-16384,16384), rng.randint(-(1<<31),(1<<31)-1))
                  for _ in range(10000)]
        instructions = 0
        for v, pitch, cosine, y in cases:
            cpu = CPU(rom)
            cpu.a[5] = cpu.a[4] = BASE
            cpu.write(BASE+0x24, 2, v)
            cpu.write(BASE+0x28, 2, pitch)
            cpu.write(0xff0012, 2, cosine)
            cpu.write(BASE+0x16, 4, y)
            cpu.run(0x6bda6, 0x6bdbe)
            updated = signed(v+20,16)
            self.assertEqual(signed(cpu.read(BASE+0x24,2),16), updated)
            self.assertEqual(signed(cpu.read(BASE+0x28,2),16), signed(pitch+(1 if cosine<0 else -1),16))
            cpu.run(0x6a174, 0x6a184)
            self.assertEqual(signed(cpu.read(BASE+0x16,4),32), signed(y-updated,32))
            instructions += cpu.count
        print(f'PASS {len(cases):,} actual donor vertical update/displacement cases; {instructions:,} original instructions; source +20/tick, signed word wrap, signed long subtraction')

    def test_native_position_projection_and_contact_sensor_mask(self):
        rom = Path(ROM).read_bytes()
        self.assertEqual(hashlib.sha256(rom).hexdigest(), SHA)
        rng = random.Random(0x6ba20)
        # Original position fields are Q3: ASR.L #3, then store word.
        values = [-2147483648, -262145, -262144, -9, -8, -7, -1, 0, 1, 7, 8, 9, 262143, 262144, 2147483647]
        for i in range(5000):
            xyz = [rng.choice(values) if i < 200 else rng.randint(-(1<<31),(1<<31)-1) for _ in range(3)]
            cpu = CPU(rom);cpu.a[4] = BASE
            for j,v in enumerate(xyz):cpu.write(BASE+0x12+4*j,4,v)
            cpu.run(0x6a1e6,0x6a204)
            self.assertEqual([signed(cpu.read(BASE+0xc+2*j,2),16) for j in range(3)], [signed(v>>3,16) for v in xyz])
        # Exact donor support flags: the four signed sensor readings are
        # independently compared against 4; their signed mean is kept.
        # This is the source sensor law, not a four-wheel spring solver.
        for i in range(5000):
            values = [rng.choice([-32768,-1,0,3,4,5,32767]) if i < 1000 else rng.randint(-32768,32767) for _ in range(4)]
            cpu=CPU(rom)
            for j,v in enumerate(values):cpu.write(0xff001e+2*j,2,v)
            cpu.run(0x6ba20,0x6baaa)
            self.assertEqual(cpu.read(0xff489c+0x4c,1),sum((1<<j) for j,v in enumerate(values) if v<4))
            self.assertEqual(signed(cpu.read(0xff495a,2),16),sum(values)>>2)
        print('PASS 5000 original Q3 projections and 5000 native signed sensor-mask/mean cases')

    def test_static_native_update_scheduler_witnesses(self):
        rom=Path(ROM).read_bytes();self.assertEqual(hashlib.sha256(rom).hexdigest(),SHA)
        # The level-six vector reaches the VBlank counter increment.
        self.assertEqual(int.from_bytes(rom[0x78:0x7c],'big'),0x678b8)
        self.assertEqual(hashlib.sha256(rom[0x678bc:0x678c2]).hexdigest(),
                         '7cd731604a4f6e8fa0da9c57dd947e086a34ac97767d96b4998e1f35d0b092f1')
        # Both main driver-loop paths invoke the same native physics update
        # twice. The two loops have different conditions and rendering work.
        for address in (0x6818c,0x681c4,0x68b0e,0x68b2a):
            self.assertEqual(hashlib.sha256(rom[address:address+6]).hexdigest(),
                         'e115650333b5c8a6ee1bc41017d0eec67d83f35276a4e523258ce530430e4e57')
        for address,target in ((0x6be32,0x6a0c6),(0x6be5a,0x6ba1c)):
            self.assertEqual(hashlib.sha256(rom[address:address+2]).hexdigest(),
                             'ffe9aaeaa2a2d5048174df0b80599ef0197ec024c4b051bc9860cff58ef7f9f3')
            self.assertEqual(address+2+int.from_bytes(rom[address+2:address+4],'big',signed=True),target)
        print('PASS two driver-loop update calls each, separate VBlank counter, position and sensor branches; wall-clock cadence not established')

    def test_native_vblank_wait_helpers(self):
        """Execute the donor's three wait helpers with simulated counter events.

        These helpers prove which counter/input they wait on, including word
        wrap, but cannot establish game-loop wall-clock cadence without an
        emulator. Never infer a 60 Hz physics tick from this test alone.
        """
        rom=Path(ROM).read_bytes();self.assertEqual(hashlib.sha256(rom).hexdigest(),SHA)
        counter=0xff0000;input_byte=0xff0006;stop=0x200
        cases=0
        for entry in (0x67a0a,0x67a1a,0x67a2e):
            for start in (0,1,0xfffe,0xffff):
                for n in ((1,) if entry==0x67a0a else (1,2,3,15)):
                    for cancel in ((None,0,1) if entry==0x67a2e and n>1 else (None,)):
                        cpu=CPU(rom);cpu.pc=entry
                        cpu.write(cpu.a[7],4,stop);cpu.write(cpu.a[7]+4,4,n)
                        cpu.write(counter,2,start)
                        waits=0
                        compare=0x67a10 if entry==0x67a0a else 0x67a24 if entry==0x67a1a else 0x67a38
                        for _ in range(1000):
                            if cpu.pc==stop:break
                            if cpu.pc==compare:
                                if cancel is not None and waits==cancel:
                                    cpu.write(input_byte,1,1)
                                elif waits<n:
                                    waits+=1;cpu.write(counter,2,(start+waits)&65535)
                            cpu.step()
                        self.assertEqual(cpu.pc,stop,(entry,start,n,cancel))
                        self.assertEqual(waits,n if cancel is None else cancel)
                        cases+=1
        print(f'PASS {cases} actual donor wait-helper executions with simulated VBlank events; counter wrap and interruptible wait verified, not hardware cadence')

if __name__ == '__main__':
    unittest.main()
