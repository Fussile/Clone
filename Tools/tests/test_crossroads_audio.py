"""Catch an unimportable cue or two firearms accidentally sharing a report."""
import hashlib
from pathlib import Path
import re
import unittest
import wave


PROJECT = Path(__file__).resolve().parents[2]
AUDIO = PROJECT / "SourceArt/Crossroads/Audio"
NATIVE = PROJECT / "Source/Survival/Private"


class CrossroadsAudio(unittest.TestCase):
    def test_spatial_events_have_playable_recordings(self):
        events = (NATIVE / "SurvivalSoundEvents.inl").read_text()
        stems = re.findall(r"SURVIVAL_SOUND\(\w+, (\w+)\)", events)
        self.assertGreaterEqual(len(stems), 28)
        for stem in set(stems) | {"Wind", "Gust", "Brook"}:
            with self.subTest(stem=stem), wave.open(str(AUDIO / (stem + ".wav"))) as sound:
                self.assertEqual((sound.getnchannels(), sound.getsampwidth(), sound.getframerate()), (1, 2, 24000))
                self.assertGreater(sound.getnframes(), 100)
                self.assertTrue(any(sound.readframes(sound.getnframes())))

    def test_every_firearm_has_distinct_indoor_and_outdoor_audio(self):
        arsenal = (NATIVE / "SurvivalArsenal.h").read_text().split("inline int32 FirearmIndex")[0]
        models = re.findall(r'\{ESurvivalItem::(?:Sidearm|Rifle), TEXT\("([^"]*)"\)', arsenal)
        source = (NATIVE / "SurvivalAcoustics.cpp").read_text()
        names = re.findall(r'TEXT\("(\w+)"\)', source.split("GunStems[]={")[1].split("};")[0])
        expected = ["Pistol", "Sniper"] + [{"HK416":"Rifle", "Python357":"Python"}.get(m, m) for m in models[2:]]
        self.assertEqual(names, expected)
        recordings = set()
        for name in names:
            for environment in ("Room", "Open"):
                with wave.open(str(AUDIO / (name + environment + ".wav"))) as sound:
                    checksum = hashlib.sha256(sound.readframes(sound.getnframes())).digest()
                    self.assertNotIn(checksum, recordings, name + environment)
                    recordings.add(checksum)
