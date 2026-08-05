from playwright.sync_api import sync_playwright
import time

with sync_playwright() as p:
    browser = p.firefox.launch(headless=True)
    context = browser.new_context(
        user_agent="Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:109.0) Gecko/20100101 Firefox/115.0",
        viewport={"width": 320, "height": 480}
    )
    page = context.new_page()
    page.add_init_script("Object.defineProperty(navigator, 'webdriver', {get: () => undefined})")
    
    print("Navigating to google search...")
    page.goto("https://www.google.com/search?q=clima+km43", wait_until="networkidle")
    time.sleep(2)
    
    title = page.title()
    print("Title:", title)
    
    text = page.locator("body").inner_text()
    if "Our systems have detected unusual traffic" in text or "about this" in text.lower():
        print("CAPTCHA DETECTED :(")
    else:
        print("NO CAPTCHA! Success!")
    
    browser.close()
