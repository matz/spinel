# The value of a write of a copy dup made is used: as a call's argument,
# in a local, or as the method's value. The Arrays stay boxed, and an Integer
# the callee appends is kept.
class Transport
  def initialize(n) = @n = n
  def n = @n
end
class Pool
  def initialize
    @jobs = []
    @snap = []
    @other = []
    @third = []
  end
  def push(job) = @jobs.push(job)
  def grow(list)
    list << 7
    list.length
  end
  def via_arg = grow(@snap = @jobs.dup)
  def via_local
    x = (@other = @jobs.dup)
    x << 8
    x.length
  end
  def via_value = @third = @jobs.dup
  def snap = @snap
  def other = @other
end
pool = Pool.new
pool.push(Transport.new(1))
p pool.via_arg
p pool.snap.length
p pool.via_local
p pool.other.length
p pool.via_value.length
