# ConditionVariable#wait(mutex, timeout) on a boxed value, in a program that
# reads Process as a value: the Process arm of the call runs only when the
# value is Process, and there its Mutex argument raises CRuby's TypeError.
def wait_on(slots, lock)
  lock.synchronize do
    cv = slots["cv"]
    cv.wait(lock, 0.01)
  end
end

slots = { "cv" => ConditionVariable.new, "count" => 1 }
wait_on(slots, Mutex.new)
p Process.clock_gettime(Process::CLOCK_MONOTONIC) > 0
p [Process].size
begin
  wait_on({ "cv" => Process, "count" => 1 }, Mutex.new)
rescue TypeError => e
  p e.message
end
