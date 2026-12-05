#!/usr/bin/env python3
"""Test Bridge audio-capture checks without requiring an emulator or SDK."""
import struct
import sys
import tempfile
import types
import unittest
import wave
from pathlib import Path

sys.modules.setdefault("altirra_bridge",types.SimpleNamespace(AltirraBridge=object))
from probe_atari8_bridge_audio_phase import capture


class FakeBridge:
    def __init__(self,pal):
        self.pal=pal
        self.stopped=False

    def _cmd_ok(self,command):
        if command.startswith("AUDIO_RECORD start path="):
            path=command.split("=",1)[1]
            with wave.open(path,"wb") as output:
                output.setnchannels(1)
                output.setsampwidth(2)
                output.setframerate(44100)
                output.writeframes(struct.pack("<22050h",*([100,-100]*11025)))
            return {"pal":self.pal}
        if command=="AUDIO_RECORD stop":
            self.stopped=True
            return {}
        raise AssertionError(command)

    def frame(self,count):
        assert count==60

    def clock(self):
        return {}


class TestCapture(unittest.TestCase):
    def test_standards_and_cleanup(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"audio.wav"
            for pal in (False,True):
                bridge=FakeBridge(pal)
                self.assertAlmostEqual(capture(bridge,path,expected_pal=pal),100,places=5)
                self.assertTrue(bridge.stopped)
            bridge=FakeBridge(True)
            with self.assertRaises(RuntimeError):
                capture(bridge,path,expected_pal=False)
            self.assertTrue(bridge.stopped)


if __name__=="__main__":
    unittest.main()
