# The copy dup makes of an object Array in an instance variable can be the
# value of an instance variable write: both Arrays hold the class's pointers,
# and clear on the original leaves the copy as it was.
class Transport
  def initialize(n) = @n = n
  def n = @n
end
class Pool
  def initialize
    @jobs = []
    @snap = nil
    @last = []
  end
  def push(job) = @jobs.push(job)
  def snapshot
    @snap = @jobs.dup
    @last = @snap.dup
    @jobs.clear
    nil
  end
  def sizes = [@jobs.length, @snap.length, @last.length]
  def snap_ns = @snap.map(&:n)
  def last_first = @last[0].n
end
pool = Pool.new
pool.push(Transport.new(1))
pool.push(Transport.new(2))
pool.snapshot
p pool.sizes
p pool.snap_ns
p pool.last_first
