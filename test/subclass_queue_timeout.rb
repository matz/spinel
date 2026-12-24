# A queue whose pop takes a default and a timeout: and calls super, and a
# subclass whose superclass is a constant that holds Queue.
class RTQ < ::Queue
  def initialize(*args)
    if args.size > 0
      raise ArgumentError, "no args"
    end
    super()
    @mutex = Mutex.new
    @cond_var = ConditionVariable.new
  end
  def push(obj)
    @mutex.synchronize { super(obj) }
    @cond_var.signal
    self
  end
  alias_method :enq, :push
  alias_method :<<, :push
  def pop(non_block = false, timeout: nil)
    if non_block && timeout
      raise ArgumentError, "can't set a timeout if non_block is enabled"
    end
    if non_block
      super(true)
    elsif timeout
      @mutex.synchronize do
        deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + timeout
        while (now = Process.clock_gettime(Process::CLOCK_MONOTONIC)) < deadline && size.zero?
          @cond_var.wait(@mutex, deadline - now)
        end
        begin
          return super(true)
        rescue ThreadError
        end
      end
      nil
    else
      super(false)
    end
  end
  alias_method :deq, :pop
  alias_method :shift, :pop
end
q = RTQ.new; q << 1; q.enq(2); p q.pop, q.pop(timeout: 0.05), q.pop(timeout: 0.01), q.size
begin; q.pop(true); rescue ThreadError => e; p e.message; end
begin; q.pop(true, timeout: 1); rescue ArgumentError => e; p e.message; end
t = Thread.new { q.deq(timeout: 2) }; q.push(:x); p t.value
t = Thread.new { q.shift }; q.push(:y); p t.value
module Collection
  TimeoutQueueImplementation = ::Queue
  private_constant :TimeoutQueueImplementation
  class TimeoutQueue < TimeoutQueueImplementation
  end
end
class Pool
  def initialize(n)
    @queue = Collection::TimeoutQueue.new
    @ws = Array.new(n) { Thread.new { loop { if j = @queue.pop(timeout: 0.05) then j.call elsif @queue.closed? && @queue.empty? then break end } } }
  end
  def post(&b) = @queue << b
  def wait = (@queue.close; @ws.each(&:join))
end
out = Queue.new; pool = Pool.new(3); 10.times { |i| pool.post { out << i } }; pool.wait
p out.size, 10.times.sum { out.pop }
