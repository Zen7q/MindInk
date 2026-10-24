"""Explicit operator retry for retained failed jobs; never prints private audio/text."""

import argparse

from mindink.config import Settings
from mindink.jobs import JobStore

parser = argparse.ArgumentParser()
parser.add_argument("job_id")
args = parser.parse_args()
settings = Settings()
store = JobStore(settings.queue_path, settings.queue_max_jobs)
job = store.get(args.job_id)
if not job or job["status"] != "failed":
    parser.error("Job not found or not failed")
store.update(args.job_id, status="pending", attempts=0, next_at=0, error=None)
print("Job scheduled for retry:", args.job_id)
