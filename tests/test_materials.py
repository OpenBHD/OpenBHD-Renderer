import unittest
import numpy as np
from materials import bake


class MaterialTests(unittest.TestCase):
    def test_atlas(self):
        atlas = bake()
        self.assertEqual(atlas.shape, (1024, 1024, 4))
        self.assertEqual(atlas.dtype, np.uint8)
        normals = atlas[:, :, :2].astype(float)/127.5-1
        self.assertLessEqual(np.max(np.sum(normals**2, axis=2)), 1.015)
        for y in (0, 512):
            for x in (0, 512):
                tile = atlas[y:y+512, x:x+512]
                self.assertTrue(np.all(tile.std(axis=(0, 1)) > 2))
                self.assertTrue(np.all(abs(tile[:, :, :2].mean(axis=(0, 1))-127.5) < 2))
        self.assertLess(atlas[512:, :512, 2].mean(), atlas[:512, :512, 2].mean())
