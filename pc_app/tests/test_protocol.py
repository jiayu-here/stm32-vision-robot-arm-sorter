import struct
import unittest

from arm_sorter.protocol import Frame, FrameParser, MessageType, crc16_ccitt, make_joint_payload, make_pick_payload


class ProtocolTests(unittest.TestCase):
    def test_known_crc_vector(self):
        self.assertEqual(crc16_ccitt(b"123456789"), 0x29B1)

    def test_frame_round_trip_with_split_input(self):
        encoded = Frame(MessageType.PICK, 7, make_pick_payload(123, -45, 15, 2)).encode()
        parser = FrameParser()
        self.assertEqual(parser.feed(encoded[:4]), [])
        frames = parser.feed(encoded[4:])
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0].message_type, MessageType.PICK)
        self.assertEqual(frames[0].sequence, 7)
        self.assertEqual(struct.unpack("<hhhB", frames[0].payload), (123, -45, 15, 2))

    def test_parser_recovers_after_noise_and_bad_crc(self):
        good = Frame(MessageType.HOME, 9).encode()
        bad = bytearray(Frame(MessageType.HELLO, 8).encode())
        bad[-1] ^= 0xFF
        frames = FrameParser().feed(b"noise" + bad + good)
        self.assertEqual([(frame.message_type, frame.sequence) for frame in frames], [(MessageType.HOME, 9)])

    def test_joint_validation(self):
        payload = make_joint_payload((0, 45.5, 90, 135, 180))
        self.assertEqual(struct.unpack("<5H", payload), (0, 455, 900, 1350, 1800))
        with self.assertRaises(ValueError):
            make_joint_payload((0, 0, 0, 0, 181))


if __name__ == "__main__":
    unittest.main()

