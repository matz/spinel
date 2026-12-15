# An Array of a class's instances in an instance variable, with dup among
# its uses: the copy has the same elements, and clear on the original
# leaves the copy as it was, also when the copy is the value of a
# Mutex#synchronize block. With the inline RBS declaration and without.
class Transport
  def initialize(n) = @n = n
  def n = @n
end
class Pool
  # @rbs @jobs: Array[Transport]

  def initialize
    @jobs = []
    @mutex = Mutex.new
  end
  def push(job)
    @mutex.synchronize { @jobs << job }
    nil
  end
  def size = @jobs.length
  def idle? = @jobs.empty?
  def next_job
    job = nil
    @mutex.synchronize { job = @jobs.shift }
    job
  end
  def snapshot = @jobs.dup
  def drain
    all = @mutex.synchronize do
      copy = @jobs.dup
      @jobs.clear
      copy
    end
    all
  end
  def take
    copy = nil
    @mutex.synchronize do
      copy = @jobs.dup
      @jobs.clear
    end
    copy
  end
end
class Bare
  def initialize = @jobs = []
  def push(job) = @jobs.push(job)
  def drain
    copy = @jobs.dup
    @jobs.clear
    copy
  end
  def size = @jobs.length
end
pool = Pool.new
pool.push(Transport.new(1))
pool.push(Transport.new(2))
pool.push(Transport.new(3))
p pool.size
p pool.next_job.n
snap = pool.snapshot
p snap.length
all = pool.drain
p all.length, all[0].n, all[1].n
p pool.size, pool.idle?, snap.length
p pool.drain.length
pool.push(Transport.new(4))
t = pool.take
p t.length, t[0].n, pool.size
bare = Bare.new
bare.push(Transport.new(7))
d = bare.drain
p d.length, d[0].n, bare.size
a = [Transport.new(8), Transport.new(9)]
b = a.dup
a.clear
p a.length, b.length, b[1].n
