# A thread killed or raised in as a ConditionVariable#broadcast wakes it. The
# broadcast takes its waiters off the list and then wakes them; a #kill in
# between woke the thread a second time, and it was run while it was parked on
# the Mutex, which broke that list: other waiters slept for good.
class Stop < StandardError; end

def round(way)
  mutex = Mutex.new
  ready = ConditionVariable.new
  done = false
  waiting = 0
  threads = 6.times.map do
    Thread.new do
      begin
        mutex.synchronize do
          waiting += 1
          ready.wait(mutex) until done
        end
      rescue Stop
        nil
      end
    end
  end
  Thread.pass until mutex.synchronize { waiting == 6 }
  other = Thread.new do
    [1, 3].each { |i| way == :kill ? threads[i].kill : threads[i].raise(Stop) }
  end
  mutex.synchronize do
    done = true
    ready.broadcast
  end
  other.join
  threads.count { |t| t.join(20).nil? }
end

[:kill, :raise].each do |way|
  stuck = 0
  2000.times do
    stuck = round(way)
    break if stuck > 0
  end
  puts "#{way}: #{stuck} asleep"
end
