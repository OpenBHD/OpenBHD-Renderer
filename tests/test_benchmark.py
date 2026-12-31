import io
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

import benchmark


class BenchmarkTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.frames = self.root / "bhd-frames.csv"

    def test_gameplay_window_and_delayed_gpu(self):
        self.frames.write_text(
            "frame,0,90,24,1\nframe,1,80,200,0\nframe,2,70,25,1\n"
            "frame,3,4,30,1,extra\nframe,4,999,50,1\nframe,5,3,55,1\n"
        )
        (self.root / "bhd-gpu.csv").write_text(
            "gpu,4,500,extra\ngpu,2,2\ngpu,3,1\ngpu,5,4\n"
        )
        self.assertEqual(benchmark.capture(self.root, 1, 2), ([4, 999], [500, 1]))

    def test_percentiles_and_stalls(self):
        times = [16.67] * 94 + [17, 18, 19, 20, 21, 500]
        result = benchmark.summary(times[::-1])
        self.assertEqual(result, "n=100  median=16.670  p95=17.000  p99=21.000  >16.67ms=6")

    def test_default_warmup_cli_and_missing_gpu(self):
        self.frames.write_text("".join(f"frame,{i},{i},25,1\n" for i in range(202)))
        self.assertEqual(benchmark.capture(self.frames), ([200, 201], []))
        output = io.StringIO()
        with redirect_stdout(output):
            benchmark.main([f"A={self.root}", f"B={self.frames}", "--limit", "1"])
        for label in "AB":
            self.assertIn(f"{label}  frame ms  n=1  median=200.000", output.getvalue())
            self.assertIn(f"{label}  GPU ms    unavailable", output.getvalue())

    def test_invalid_or_insufficient_data(self):
        self.frames.write_text("frame,1,12,20,1\n")
        with self.assertRaisesRegex(ValueError, "no gameplay"):
            benchmark.capture(self.root)
        self.frames.write_text("frame,1,nan,25,1\n")
        with self.assertRaisesRegex(ValueError, "line 1"):
            benchmark.capture(self.root)


if __name__ == "__main__":
    unittest.main()
