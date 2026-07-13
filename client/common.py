import json
import os
import urllib.error
import urllib.request

BASE_URL = os.environ.get("TASKGRID_URL", "http://localhost:8080")

def request(method, path, data=None):
    body = None if data is None else json.dumps(data).encode()
    req = urllib.request.Request(BASE_URL + path, data=body, method=method,
                                 headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req) as response:
            return json.load(response)
    except urllib.error.HTTPError as exc:
        message = json.load(exc).get("error", str(exc))
        raise SystemExit(f"TaskGrid error: {message}") from exc
    except urllib.error.URLError as exc:
        raise SystemExit(f"Cannot reach TaskGrid at {BASE_URL}: {exc.reason}") from exc
