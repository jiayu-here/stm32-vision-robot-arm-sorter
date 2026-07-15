import unittest
from time import sleep

from arm_sorter.calibration import WorkspaceCalibration
from arm_sorter.camera import SyntheticCamera
from arm_sorter.controller import SortingController
from arm_sorter.links import VirtualRobotLink
from arm_sorter.models import ControlMode
from arm_sorter.vision import ColorDetector


class ControllerTests(unittest.TestCase):
    def test_automatic_sorting_closes_the_loop(self):
        calibration = WorkspaceCalibration.default()
        camera = SyntheticCamera(calibration)
        link = VirtualRobotLink(camera.remove_nearest, duration_s=0.001)
        controller = SortingController(link)
        controller.set_mode(ControlMode.AUTO)
        controller.set_running(True)
        detector = ColorDetector(calibration)
        for _ in range(80):
            _, frame = camera.read()
            controller.update(detector.detect(frame))
            sleep(0.002)
            if link.status.completed_picks == 4:
                break
        self.assertEqual(link.status.completed_picks, 4)
        self.assertEqual(link.status.failed_picks, 0)

    def test_emergency_stop_blocks_pick(self):
        link = VirtualRobotLink()
        link.emergency_stop()
        with self.assertRaises(RuntimeError):
            from arm_sorter.models import ObjectClass, PickTask

            link.send_pick(PickTask(ObjectClass.RED, 180, 0))


if __name__ == "__main__":
    unittest.main()

