# The stack runs out in Mutex#synchronize, at a wait, or in a look at the
# pending interrupts. The Mutex is not left locked, and the Queue and the
# interrupts answer after the SystemStackError. A run that hangs ends at the
# deadline.
require "rbconfig"

class Stop < StandardError; end

Thread.new do
  sleep 60
  puts "hung"
  $stdout.flush
  exit!(1)
end

$last = 0

# op runs in the last frames only: from is counted by a first run without it
def deep(n, from, op)
  $last = n
  op.call if n >= from
  deep(n + 1, from, op) + 1
end

def below(k, from, op) = k == 0 ? deep(0, from, op) : below(k - 1, from, op) + 1

def overflow(k, from, op)
  below(k, from, op)
  false
rescue SystemStackError
  true
end

Thread.new { overflow(0, 1 << 40, -> {}) }.join
LAST = $last

def try(op) = (0...6).map { |k| Thread.new { overflow(k, LAST - 60, op) }.value }.uniq

mutex = Mutex.new
cond = ConditionVariable.new
p try(-> { mutex.synchronize { 1 } }), mutex.locked?
p try(-> { mutex.synchronize { cond.wait(mutex, 0.0001) } }), mutex.locked?

queue = Queue.new
reader, _writer = IO.pipe
masked = lambda do |op|
  (0...6).map do |k|
    go = Queue.new
    t = Thread.new do
      over = nil
      begin
        Thread.handle_interrupt(Stop => :never) do
          go.pop
          over = overflow(k, LAST - 60, op)
        end
      rescue Stop
        over
      end
    end
    Thread.pass until go.num_waiting == 1
    t.raise(Stop)
    go << 1
    t.value
  end.uniq
end
p masked.(-> { Thread.pending_interrupt?(Stop) })
p masked.(-> { IO.select([reader], nil, nil, 0.0001) })
over = false
feeder = Thread.new { queue.num_waiting > 0 ? queue << 1 : Thread.pass until over }
p masked.(-> { queue.pop })
over = true
feeder.join
queue.clear
queue << 3
p queue.pop

# The Mutex in stacks of other sizes, where the exception itself has no room
# in the frame of synchronize. The child ends by a deadline of its own, and holds
# no stream of this process, which a caller would wait for after a hang.
LOCKED = <<~'RUBY'
  Thread.new { sleep 20; exit!(1) }
  def deep(mutex, n) = (mutex.synchronize { n }; deep(mutex, n + 1) + 1)
  def below(mutex, k) = k == 0 ? deep(mutex, 0) : below(mutex, k - 1) + 1
  p((0...16).map { |k|
    mutex = Mutex.new
    Thread.new do
      below(mutex, k)
    rescue SystemStackError
      mutex.locked?
    end.value
  }.uniq)
RUBY
%w[256k 512k].each do |size|
  IO.popen({ "SPINEL_FIBER_STACK" => size }, [RbConfig.ruby, "-e", LOCKED], err: [:child, :out]) { |io| puts io.read }
end
