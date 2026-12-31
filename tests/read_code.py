"""Reads the code off the drawn screen: as it is, and as a blurred, tilted photo. read_code.py FOLDER"""
import sys
import cv2
import numpy as np
import zxingcpp
d = sys.argv[1]
want = open(d + "/code.txt").read()
im = cv2.imread(d + "/code.ppm")
h, w = im.shape[:2]
tilt = cv2.getPerspectiveTransform(np.float32([[0, 0], [w, 0], [w, h], [0, h]]), np.float32([[90, 60], [1890, 130], [1840, 1130], [130, 1080]]))
photo = cv2.GaussianBlur(cv2.warpPerspective(im, tilt, (1960, 1200), flags=cv2.INTER_CUBIC), (5, 5), 0)
photo = np.clip(photo * 0.7 + 30 + np.random.default_rng(1).normal(0, 8, photo.shape), 0, 255).astype("uint8")
for name, p in (("screen", im), ("photo", photo)):
    got = [r.text for r in zxingcpp.read_barcodes(p)]
    assert got == [want], (name, got)
print("the code can be read")
