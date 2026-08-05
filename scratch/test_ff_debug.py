import subprocess
import time
import urllib.request
import json
import os

profile_dir = "/tmp/ff_prof"
os.makedirs(profile_dir, exist_ok=True)
print("Starting firefox...")
p = subprocess.Popen([
    "firefox",
    "--headless",
    "--no-remote",
    "--remote-debugging-port=9222",
    "--profile", profile_dir
])

for i in range(10):
    time.sleep(1)
    try:
        req = urllib.request.urlopen("http://localhost:9222/json/list")
        print("Success:", req.read())
        break
    except Exception as e:
        print("Waiting...", e)

p.kill()
