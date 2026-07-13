import argparse
import json
from common import request

parser = argparse.ArgumentParser(description="Get TaskGrid task status and result")
parser.add_argument("--task-id", required=True)
args = parser.parse_args()
print(json.dumps(request("GET", f"/tasks/{args.task_id}"), indent=2))
