import argparse
from common import request

parser = argparse.ArgumentParser(description="Submit a TaskGrid job")
parser.add_argument("--tasks", type=int, required=True)
parser.add_argument("--type", choices=["sleep", "cpu", "reverse"], required=True)
parser.add_argument("--payload", default="", help="milliseconds, iterations, or text")
args = parser.parse_args()
result = request("POST", "/jobs", {"tasks": args.tasks, "type": args.type, "payload": args.payload})
print(result["job_id"])
