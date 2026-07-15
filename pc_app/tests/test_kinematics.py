import unittest

from arm_sorter.kinematics import UnreachableTarget, forward_kinematics, inverse_kinematics


class KinematicsTests(unittest.TestCase):
    def test_inverse_forward_round_trip(self):
        target = (180.0, 0.0, 80.0)
        angles = inverse_kinematics(*target)
        actual = forward_kinematics(angles[0], angles[1], angles[2])
        for expected, value in zip(target, actual):
            self.assertAlmostEqual(value, expected, places=4)

    def test_side_target(self):
        target = (160.0, 70.0, 90.0)
        angles = inverse_kinematics(*target)
        actual = forward_kinematics(angles[0], angles[1], angles[2])
        for expected, value in zip(target, actual):
            self.assertAlmostEqual(value, expected, places=4)

    def test_rejects_unreachable_target(self):
        with self.assertRaises(UnreachableTarget):
            inverse_kinematics(500, 0, 0)


if __name__ == "__main__":
    unittest.main()

