# A call with no block on a one-class hash's values whose argument runs
# code: the fallback copies the array before the call runs its arguments,
# so such a call is refused rather than read a copy an argument may have
# made stale. `@jobs.values.last(2)` compiles (test/hash_values_obj_array_enum.rb).
class Job
  attr_reader :pid
  def initialize(pid) = @pid = pid
end
class JobManager
  def initialize
    @jobs = {}
  end
  def add(job) = @jobs[job.pid] = job
  def probe = @jobs.values.last(@jobs.size)
end
m = JobManager.new
m.add(Job.new(1))
m.add(Job.new(2))
p m.probe.size
