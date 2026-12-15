# spinel: rbs-seed-run
# An ivar the signatures type as a nilable handle (Thread?, Fiber?, IO?,
# Random?, Queue?, Mutex?, ConditionVariable?) holds nil once the program
# passes nil in: a call on it raises NoMethodError, as CRuby's does, where
# the typed call read the NULL handle (a crash, IOError, a seed of 0), and
# the reader answers nil
class NilHandleThread
  def put(x) = @b = x
  def ask = @b.alive?
  attr_reader :b
end
class NilHandleFiber
  def put(x) = @b = x
  def ask = @b.alive?
  attr_reader :b
end
class NilHandleIO
  def put(x) = @b = x
  def ask = @b.fileno
  attr_reader :b
end
class NilHandleRandom
  def put(x) = @b = x
  def ask = @b.seed
  attr_reader :b
end
class NilHandleQueue
  def put(x) = @b = x
  def ask = @b.size
  attr_reader :b
end
class NilHandleMutex
  def put(x) = @b = x
  def ask = @b.locked?
  attr_reader :b
end
class NilHandleCondvar
  def put(x) = @b = x
  def ask = @b.signal
  attr_reader :b
end

def check(o, v)
  o.put(v)
  p o.ask.class
  o.put(nil)
  p o.b
  begin
    o.ask
  rescue NoMethodError => e
    p e.message
  end
end
check(NilHandleThread.new, Thread.new { 1 }.join)
check(NilHandleFiber.new, Fiber.new { 2 })
check(NilHandleIO.new, $stdout)
check(NilHandleRandom.new, Random.new(1))
check(NilHandleQueue.new, Queue.new)
check(NilHandleMutex.new, Mutex.new)
check(NilHandleCondvar.new, ConditionVariable.new)
