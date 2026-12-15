# An inline RBS type that names Mutex, ConditionVariable, Queue or
# SizedQueue (also as Thread::Mutex and so on) pins the slot, as it does for
# another builtin class: no "names no type Spinel can pin" warning, and a
# parameter that two call sites pass a Mutex through stays a Mutex slot.
class Box
  # @rbs @mutex: Mutex
  # @rbs @cv: Thread::ConditionVariable
  # @rbs @q: Queue
  # @rbs @sq: Thread::SizedQueue

  def initialize
    @mutex = Mutex.new
    @cv = ConditionVariable.new
    @q = Queue.new
    @sq = SizedQueue.new(2)
  end

  #: () -> Integer
  def go
    @q << 1
    @sq << 2
    @mutex.synchronize { @cv.signal }
    @q.size + @sq.size
  end
end

class Worker
  #: (Thread::Mutex) -> void
  def initialize(lock)
    @lock = lock
  end

  #: () -> Integer
  def run = @lock.synchronize { 1 }
end

class Plain
  def lock = Mutex.new
end

class Waiter
  #: (ConditionVariable, Thread::Queue) -> Integer
  def self.size_after(cv, queue)
    cv.signal
    queue.size
  end
end

locks = [Mutex.new, Plain.new.lock]
puts Box.new.go
puts Worker.new(locks[ARGV.size]).run
puts Waiter.size_after(ConditionVariable.new, Queue.new)
