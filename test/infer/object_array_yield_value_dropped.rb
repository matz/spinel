# The call that throws the value away is the last value of a block, given
# to a method of the program's whose yield is itself the last value of an
# each's block (each_session): nothing reads it. session.drain on a boxed
# Session or Tunnel may reach Server#drain, whose value is @jobs through
# Server#stop and Pool#stop, and it kept @jobs a boxed poly array.
# infer-test checks that @jobs is an sp_PtrArray.
class Job
  def initialize(n) = @n = n
  def refuse = @n
end
class Pool
  def initialize = @jobs = []
  def submit(job); @jobs << job; nil; end
  def take = @jobs.shift
  def stop = @jobs.each { |job| job.refuse }
end
class Session
  def drain = nil
end
class Tunnel
  def drain = 1
end
class Server
  def initialize
    @pool = Pool.new
    @sessions = [Session.new, Tunnel.new]
  end
  attr_reader :pool
  def each_session
    list = @sessions
    list.each { |session| yield session }
  end
  def stop
    each_session { |session| session.drain }
    @pool.stop
  end
  def drain = stop
end
s = Server.new
s.pool.submit(Job.new(3))
p s.pool.take.class
s.drain
p :ok
