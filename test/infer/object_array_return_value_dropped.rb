# A method whose value is an Array of one class (Pool#stop answers @jobs,
# as each answers its receiver), reached by a call whose value is thrown
# away. `[Session.new, s][ARGV.size].drain` is a call on a boxed receiver,
# which may be a Server: it killed Server#drain's return slot, and the
# union with it kept @jobs a boxed poly array, though the value goes
# nowhere. Server#stop's own `stop` and `@pool.stop` are the same story
# a call deeper. infer-test checks that @jobs is an sp_PtrArray.
class Job
  def initialize(n) = @n = n
  def refuse = @n
end
class Pool
  def initialize = @jobs = []
  def submit(job) = @jobs << job
  def take = @jobs.shift
  def stop = @jobs.each { |job| job.refuse }
end
class Session
  def drain = nil
end
class Server
  def initialize = @pool = Pool.new
  attr_reader :pool
  def stop = @pool.stop
  def drain = stop
end
s = Server.new
s.pool.submit(Job.new(3))
p s.pool.take.class
[Session.new, s][ARGV.size].drain
p :ok
