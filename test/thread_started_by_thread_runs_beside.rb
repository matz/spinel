# spinel: not-cruby -- Spinel places green threads on a pool of workers.
# With room for main and three helpers, the spawner and both children
# should occupy three distinct workers (#12560). Read their IDs directly
# since correctly placed workers can still take turns on a single CPU.
ENV["SPINEL_WORKERS"] = "4"

module Placement
  ffi_source "int test_worker_id(void) { return sp_worker_id; }"
  ffi_func :test_worker_id, [], :int
end

spawner = Thread.new do
  ready = Queue.new
  release = Queue.new
  first = Thread.new do
    ready << Placement.test_worker_id
    release.pop
  end

  # Keep the first child pinned until the second has run.
  first_worker = ready.pop
  second_worker = Thread.new { Placement.test_worker_id }.value
  release << true
  first.join
  [Placement.test_worker_id, first_worker, second_worker].uniq.size
end

p spawner.value
