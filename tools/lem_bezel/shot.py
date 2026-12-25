"""Pages to PNG, with Chromium."""
import os
from playwright.sync_api import sync_playwright
import sys
J={'decal':(5120,2160),'emit':(5120,2160),'ball':(2048,1024),**{f'lamp{i}':(492,470) for i in range(5)}}
with sync_playwright() as p:
    b=p.chromium.launch(args=['--no-sandbox'])
    for n in (sys.argv[1:] or J):
        pg=b.new_page(viewport=dict(zip(('width','height'),J[n]))); pg.goto(f'file://{os.getcwd()}/{n}.html'); pg.screenshot(path=n+'.png',omit_background=True); pg.close()
