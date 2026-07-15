import tempfile
import unittest
from pathlib import Path

from arm_sorter.calibration import WorkspaceCalibration


class CalibrationTests(unittest.TestCase):
    def test_default_corner_mapping(self):
        calibration = WorkspaceCalibration.default()
        self.assertAlmostEqual(calibration.pixel_to_robot(100, 80)[0], 100, places=3)
        self.assertAlmostEqual(calibration.pixel_to_robot(540, 400)[1], 150, places=3)

    def test_save_and_load(self):
        calibration = WorkspaceCalibration.default()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "calibration.json"
            calibration.save(path)
            loaded = WorkspaceCalibration.load(path)
            self.assertEqual(tuple(round(value, 4) for value in loaded.pixel_to_robot(320, 240)), (180.0, 0.0))

    def test_requires_four_points(self):
        with self.assertRaises(ValueError):
            WorkspaceCalibration.from_points([(0, 0)] * 3, [(1, 1)] * 3)


if __name__ == "__main__":
    unittest.main()

