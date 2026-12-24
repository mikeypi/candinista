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
        mux = {f['value']: f for f in result['mux']}
        self.assertEqual(mux[1]['count'], 1)
        self.assertEqual(mux[2]['count'], 2)
        self.assertGreater(mux[1]['hz'], 0)
        self.assertAlmostEqual(mux[2]['hz'], 2 * mux[1]['hz'])
        self.assertGreater(result['elapsed_ms'], 0)
        next_result = self.monitor.snapshot(self.token)
        self.assertEqual(next_result['frames'][0]['hz'], 0)
        self.assertTrue(all(f['hz'] == 0 for f in next_result['mux']))
        self.assertGreaterEqual(next_result['elapsed_ms'], result['elapsed_ms'])
        self.socket.frame(EFF | 0xb000, [1, 11])
        self.socket.frame(EFF | 0xb000, [3, 99])  # untracked mux
        self.wait_count(6)
        third = {f['value']: f for f in self.monitor.snapshot(self.token)['mux']}
        self.assertEqual(third[1]['count'], 2)
        self.assertEqual(third[2]['count'], 2)
        self.assertGreater(third[1]['hz'], 0)
        self.assertEqual(third[2]['hz'], 0)

    def test_ignored_frames(self):
        self.socket.frame(RTR | 0x123, [])
        self.socket.frame(ERR | 0x123, [])
        self.socket.frames.put(b'bad')
        self.socket.frame(0x321, [42])
        self.wait_count(1)
        result = self.monitor.snapshot(self.token)
        self.assertEqual(result['ignored'], 3)
        self.assertEqual(len(result['frames']), 1)

    def test_byte_activity_between_polls_and_variable_dlc(self):
        # No poll until several transitions have occurred, including a
        # transient byte value absent from the latest payload.
        for payload in ([0x10, 0xff], [0x13, 0xff], [0x10], [],
                        [0x10, 0x7f, 0x80]):
            self.socket.frame(0x123, payload)
        self.socket.frame(EFF | 0x123, [0x42])
        self.wait_count(6)
        result = self.monitor.snapshot(self.token)
        standard, extended = sorted(result['frames'], key=lambda f: f['extended'])
        self.assertEqual(standard['count'], 5)
        self.assertEqual(standard['bytes'], [0x10, 0x7f, 0x80])
        # Public order: samples, min, max, changes, varying mask.
        self.assertEqual(standard['byte_stats'], [
            [4, 0x10, 0x13, 2, 0x03],
            [3, 0x7f, 0xff, 1, 0x80],
            [1, 0x80, 0x80, 0, 0],
        ])
        self.assertEqual(extended['byte_stats'], [[1, 0x42, 0x42, 0, 0]])
        self.socket.frame(0x123, [0x00])
        self.wait_count(7)
        second = next(f for f in self.monitor.snapshot(self.token)['frames']
                      if not f['extended'])
        self.assertEqual(second['bytes'], [0])
        self.assertEqual(second['byte_stats'], [
            [5, 0, 0x13, 3, 0x13], [3, 0x7f, 0xff, 1, 0x80],
            [1, 0x80, 0x80, 0, 0],
        ])
        # A previously returned snapshot is immutable from the caller's POV.
        self.assertEqual(standard['byte_stats'][0], [4, 0x10, 0x13, 2, 0x03])
        self.assertEqual(standard['bytes'], [0x10, 0x7f, 0x80])

    def test_byte_activity_resets_with_session(self):
        self.socket.frame(0x123, [0])
        self.socket.frame(0x123, [255])
        self.wait_count(2)
        self.assertEqual(self.monitor.snapshot(self.token)['frames'][0]['byte_stats'],
                         [[2, 0, 255, 1, 255]])
        self.monitor.stop(self.token)
        self.socket = FakeSocket()
        self.token = self.monitor.start('can0', [])['token']
        self.socket.frame(0x123, [17])
        self.wait_count(1)
        self.assertEqual(self.monitor.snapshot(self.token)['frames'][0]['byte_stats'],
                         [[1, 17, 17, 0, 0]])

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
