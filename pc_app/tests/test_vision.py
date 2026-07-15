import unittest

from arm_sorter.calibration import WorkspaceCalibration
from arm_sorter.camera import SyntheticCamera
from arm_sorter.models import ObjectClass
from arm_sorter.vision import ColorDetector


class VisionTests(unittest.TestCase):
    def test_detects_synthetic_objects(self):
        calibration = WorkspaceCalibration.default()
        camera = SyntheticCamera(calibration)
        ok, frame = camera.read()
        detections = ColorDetector(calibration).detect(frame)
        self.assertTrue(ok)
        self.assertEqual(len(detections), 4)
        self.assertEqual({item.object_class for item in detections}, {ObjectClass.RED, ObjectClass.BLUE, ObjectClass.YELLOW})

    def test_simulated_pick_removes_object(self):
        calibration = WorkspaceCalibration.default()
        camera = SyntheticCamera(calibration)
        x_mm, y_mm = calibration.pixel_to_robot(185, 160)
        self.assertTrue(camera.remove_nearest(x_mm, y_mm))
        _, frame = camera.read()
        self.assertEqual(len(ColorDetector(calibration).detect(frame)), 3)


if __name__ == "__main__":
    unittest.main()

