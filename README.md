# TaskGrid

TaskGrid is a minimal distributed job execution platform. A C++ scheduler keeps job state in memory, independent C++ workers poll for tasks, and dependency-free Python clients submit and inspect jobs.

## Run the MVP

Requirements: Docker with Compose and Python 3.

```bash
docker compose up --build -d
python client/submit_job.py --tasks 20 --type sleep --payload 500
python client/status.py --job-id job-1
python client/task_status.py --task-id task-1
python client/list_workers.py
docker compose logs -f
```

Scale workers with `docker compose up -d --scale worker=5`. Stop everything with `docker compose down`.

Task payloads are shared by every task in a job:

- `sleep`: milliseconds (default 1000, maximum 60000)
- `cpu`: loop iterations (default 1000000)
- `reverse`: text to reverse

Set `TASKGRID_URL` in the client environment to use a scheduler other than `http://localhost:8080`.

## HTTP API

| Method | Path | Purpose |
|---|---|---|
| `POST` | `/jobs` | Submit `{ "tasks": N, "type": "sleep|cpu|reverse", "payload": "..." }` |
| `GET` | `/jobs/{id}` | Job state and task counts |
| `GET` | `/tasks/{id}` | Task state and result |
| `GET` | `/workers` | Registered workers |
| `POST` | `/workers/register` | Register a worker |
| `POST` | `/workers/task` | Claim one queued task |
| `POST` | `/tasks/{id}/report` | Report completion or failure |

## Local C++ build

The runtime targets Linux because the container deployment uses POSIX sockets.

```bash
cmake -S . -B build
cmake --build build -j
```

This MVP intentionally stores everything in memory. Scheduler restarts lose jobs, workers use polling, and running tasks are not recovered when a worker dies.

# TaskGrid----Distributed-Job-Execution-Platform
