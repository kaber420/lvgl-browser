from playwright.sync_api import sync_playwright
import os

with sync_playwright() as p:
    print(p.chromium.executable_path)
