from common import request

workers = request("GET", "/workers")["workers"]
if not workers:
    print("No workers registered")
for worker in workers:
    print(f"{worker['worker_id']:24} {worker['state']}")
