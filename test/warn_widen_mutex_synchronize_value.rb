# Mutex#synchronize with a block returns the block's value, typed as the
# block's last expression, so a method whose last expression is the call
# keeps that type (the Makefile's infer-test compiles this with --warn-widen
# and expects no warning).
class Job
  def initialize(n) = @n = n
  def run = @n * 10
end

class Counters
  def initialize
    @mutex = Mutex.new
    @inner = Mutex.new
    @n = 3
    @jobs = [Job.new(1), Job.new(2)]
    @names = ["a", "b"]
  end

  def count = @mutex.synchronize { @n }
  def busy? = @mutex.synchronize { @n > 2 }
  def first_name = @mutex.synchronize { @names.first }
  def next_job = @mutex.synchronize { @jobs.shift }
  def nested = @mutex.synchronize { @inner.synchronize { @n + 1 } }
  def empty = @mutex.synchronize { }
  def maybe = @mutex.synchronize { @n if @n > 5 }
  def maybe_f = @mutex.synchronize { @n > 5 ? 1.5 : nil }
  def locked = @mutex.synchronize { yield }
  def bump = locked { @n += 1 }
  def read = locked { @n }

  def total
    sum = @mutex.synchronize do
      x = @n
      x + 100
    end
    sum + 1
  end
end

c = Counters.new
p c.count + 1, c.busy?, c.first_name.upcase, c.nested, c.empty, c.total
p c.next_job.run, c.next_job.run, c.next_job
p c.maybe, c.maybe_f
m = c.maybe
p m.nil?
c.bump
p c.read + 1
