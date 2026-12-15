# A block whose value a class method's receiverless yielder reads: the call
# is the class side's (C.around), so @jobs stays a boxed array though the
# instance side's around throws the value away.
class Job
  def initialize(n) = @n = n
  def v = @n
end
class Pool
  def initialize = @jobs = []
  def submit(job) = @jobs << job
  def stop = @jobs.each { |j| j.v }
end
class Session
  def drain = nil
end
class Server
  def initialize = @pool = Pool.new
  attr_reader :pool
  def drain = @pool.stop
end
class C
  def around
    yield
  end
  def self.around
    x = yield
    p x.size, x.first.v, x.class if x
    x
  end
  def self.run(receiver)
    around { receiver.drain }
  end
end
s = Server.new
s.pool.submit(Job.new(3))
C.new.around { 1 }
C.run([Session.new, s][1 - ARGV.size])
