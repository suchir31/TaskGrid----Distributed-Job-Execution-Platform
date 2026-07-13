import argparse
from common import request

parser = argparse.ArgumentParser(description="Get TaskGrid job status")
parser.add_argument("--job-id", required=True)
args = parser.parse_args()
job = request("GET", f"/jobs/{args.job_id}")
print(f"Job: {job['job_id']}  Type: {job['type']}  State: {job['state']}")
for state in ("queued", "running", "completed", "failed"):
    print(f"{state.capitalize():10} {job['counts'][state]}")
