import queue
import socket
import time
import unittest

from candinista_live import EFF, ERR, RTR, FRAME, LiveCAN


class FakeSocket:
    def __init__(self):
        self.frames = queue.Queue()
        self.closed = False

    def bind(self, interface):
        self.interface = interface

    def settimeout(self, seconds):
        self.timeout = seconds

    def recv(self, length):
        try:
            return self.frames.get(timeout=self.timeout)
        except queue.Empty:
            raise socket.timeout()

    def close(self):
        self.closed = True

    def frame(self, identifier, payload):
        self.frames.put(FRAME.pack(identifier, len(payload), bytes(payload)))


class LiveTests(unittest.TestCase):
    def setUp(self):
        self.socket = FakeSocket()
        self.monitor = LiveCAN(socket_factory=lambda: self.socket)
        self.token = self.monitor.start('can0', [[0xb000, 0, 1], [0xb000, 0, 2]])['token']

    def tearDown(self):
        self.monitor.stop(self.token)

    def wait_count(self, count):
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            with self.monitor.lock:
                if sum(f['count'] for f in self.monitor.session['frames'].values()) >= count:
                    return
            time.sleep(.005)
        self.fail('Timed out waiting for CAN frames')

    def test_receive_and_multiplex(self):
        self.socket.frame(EFF | 0xb000, [1, 10])
        self.socket.frame(EFF | 0xb000, [2, 20])
        self.socket.frame(EFF | 0xb000, [2, 21])
        self.socket.frame(0x123, [0xff])
        self.wait_count(4)
        result = self.monitor.snapshot(self.token)
        frames = {f['id']: f for f in result['frames']}
        self.assertEqual(frames[0xb000]['bytes'], [2, 21])
        self.assertEqual(frames[0xb000]['count'], 3)
        self.assertTrue(frames[0xb000]['extended'])
        self.assertGreater(frames[0xb000]['hz'], 0)
        self.assertEqual({f['value']: f['bytes'] for f in result['mux']},
                         {1: [1, 10], 2: [2, 21]})
        self.assertEqual(self.monitor.snapshot(self.token)['frames'][0]['hz'], 0)

    def test_ignored_frames(self):
        self.socket.frame(RTR | 0x123, [])
        self.socket.frame(ERR | 0x123, [])
        self.socket.frames.put(b'bad')
        self.socket.frame(0x321, [42])
        self.wait_count(1)
        result = self.monitor.snapshot(self.token)
        self.assertEqual(result['ignored'], 3)
        self.assertEqual(len(result['frames']), 1)

    def test_controls(self):
        with self.assertRaises(RuntimeError):
            self.monitor.start('can0', [])
        with self.assertRaises(RuntimeError):
            self.monitor.snapshot('bad-token')
        with self.assertRaises(ValueError):
            self.monitor.start('invalid interface', [])
        with self.assertRaises(ValueError):
            self.monitor.start('can0', [[1, 8, 0]])
        self.monitor.stop(self.token)
        self.assertTrue(self.socket.closed)
        with self.assertRaises(RuntimeError):
            self.monitor.snapshot(self.token)


if __name__ == '__main__':
    unittest.main()
