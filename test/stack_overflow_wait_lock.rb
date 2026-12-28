# The stack runs out in an operation that waits or wakes: a Queue, a Mutex, a
# Monitor, a ConditionVariable, a join, a sleep, an I/O wait, a look at the
# pending interrupts or a collection. The SystemStackError leaves no lock held
# and no thread stopped, so the same objects work after it. A masked interrupt
# is pending meanwhile, whose class the waits compare. A run that hangs ends
# at the deadline.
require "monitor"

class Stop < StandardError; end

Thread.new do
  sleep 60
  puts "hung"
  $stdout.flush
  exit!(1)
end

$last = 0
$answered = 0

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

Thread.new { overflow(0, 1 << 28, -> {}) }.join
LAST = $last

# k more frames below the recursion end the stack at another place of op
def try(count, op, other = nil)
  $over = false
  helper = other && Thread.new { other.call until $over }
  answers = (0...count).map do |k|
    ready = Queue.new
    go = Queue.new
    t = Thread.new do
      over = nil
      begin
        Thread.handle_interrupt(Stop => :never) do
          ready << 1
          go.pop
          over = overflow(k, LAST - 60, op)
        end
      rescue Stop
        over
      end
    end
    ready.pop
    t.raise(Stop)
    go << 1
    t.value
  end
  $over = true
  helper&.join
  answers.uniq
end

queue = Queue.new
sized = SizedQueue.new(1)
mutex = Mutex.new
monitor = Monitor.new
cond = ConditionVariable.new
sleeper = Thread.new { sleep }
reader, _writer = IO.pipe

p pending: try(4, -> { Thread.pending_interrupt?(Stop) })
p pop: try(8, -> { queue.pop }, -> { queue.num_waiting > 0 ? queue << 1 : Thread.pass })
p pop_timeout: try(8, -> { queue.pop(timeout: 0.0001) })
p push: try(8, -> { queue << 1 }, -> { queue.pop(timeout: 0.01) })
p sized: try(8, -> { sized << 1 }, -> { sized.pop(timeout: 0.01) })
p mutex: try(8, -> { mutex.synchronize { 1 } }, -> { mutex.synchronize { Thread.pass }; Thread.pass })
p monitor: try(8, -> { monitor.synchronize { 1 } }, -> { monitor.synchronize { Thread.pass }; Thread.pass })
p wait: try(8, -> { mutex.synchronize { cond.wait(mutex) } }, -> { cond.signal; Thread.pass })
p join: try(8, -> { sleeper.join(0.0001) })
p value: try(4, -> { Thread.new { 1 }.value })
p sleep: try(8, -> { sleep(0.0001) })
p pass: try(8, -> { Thread.pass })
p select: try(8, -> { IO.select([reader], nil, nil, 0.0001) })
p gc: try(4, -> { GC.start })

queue.clear
sized.clear
queue << 1
sized << 2
p queue.pop + sized.pop
p mutex.synchronize { cond.wait(mutex, 0.001); 3 } + monitor.synchronize { 4 }

# What was taken at the top of the stack is released near its end, where a
# thread waits for it. A release that raises has changed nothing, and one that
# answers has woken the waiter. The thread that took it lives until the waiter
# is done, as its end would release a Mutex too. The op itself notes its answer:
# what comes after it, down to the box of its value, can run out of stack too.
def descend(n, at, op)
  $last = n
  if n == at
    op.call
    throw :done
  end
  descend(n + 1, at, op) + 1
end

def below_top(k, at, op) = k == 0 ? descend(0, at, op) : below_top(k - 1, at, op) + 1

Thread.new do
  below_top(0, 1 << 28, -> {})
rescue SystemStackError
  DEEPEST = $last
end.join

def release(take, op, wait)
  (0...8).flat_map do |j|
    (0...4).map do |k|
      ready = Queue.new
      waiter = nil
      t = Thread.new do
        take.call
        waiter = Thread.new { ready << 1; wait.call }
        ready.pop
        2.times { Thread.pass }
        $answered = 0
        catch(:done) do
          below_top(k, DEEPEST - 2 * j, op)
        rescue SystemStackError
          :raised
        end
        op.call if $answered == 0
        waiter.join
        true
      rescue ThreadError => e
        e.message
      end
      t.value
    end
  end.uniq
end

# try_lock in the last frames, with the unlock in an ensure
def try_deep(n, m)
  if m.try_lock
    begin
      n + 1
    ensure
      m.unlock
    end
  end
  try_deep(n + 1, m) + 1
end

def tried(m)
  try_deep(0, m)
rescue SystemStackError
  m.locked?
end

items = Queue.new
p unlock: release(-> { mutex.lock }, -> { mutex.unlock; $answered = 1 }, -> { mutex.synchronize { 1 } })
p exit: release(-> { monitor.enter }, -> { monitor.exit; $answered = 1 }, -> { monitor.synchronize { 1 } })
p give: release(-> { 1 }, -> { items << 1; $answered = 1 }, -> { items.pop })
p tried: [tried(mutex), Thread.new { tried(mutex) }.value, Fiber.new { tried(mutex) }.resume]

# A close near the end of the stack that raises has closed nothing, so the next
# one closes. One that answers has woken the reader, given back the descriptor
# and waited for the child, and no other close follows it.
def close_near_end(io, k, back)
  $answered = 0
  Thread.new do
    catch(:done) do
      below_top(k, DEEPEST - back, -> { io.close; $answered = 1 })
    rescue SystemStackError
      :raised
    end
  end.join
  io.close if $answered == 0
end

closed = (0...96).map do |i|
  r, w = IO.pipe
  reader = Thread.new do
    r.read(1)
  rescue IOError
    :closed
  end
  Thread.pass until reader.stop?
  close_near_end(r, i % 4, i)
  begin
    w.write("x")
  rescue Errno::EPIPE
    reader.value
  ensure
    w.close
  end
end
p close: closed.uniq

waited = (0...12).map do |i|
  io = IO.popen("true")
  pid = io.pid
  close_near_end(io, 0, 100 * i)
  begin
    Process.wait(pid)
  rescue Errno::ECHILD
    :waited
  end
end
p popen: waited.uniq

# A spawn that raises has closed the files its redirections opened
def open_fds = Dir.children("/dev/fd").size

GC.start   # (closes what was left open above)
before = open_fds
(0...64).each do |i|
  Thread.new do
    catch(:done) { below_top(0, DEEPEST - 16 * i, -> { Process.wait(spawn("true", out: File::NULL, err: File::NULL)) }) }
  rescue SystemStackError
    :raised
  end.join
end
p spawn: open_fds - before
