# ConditionVariable#wait on a local that a Hash's value writes and that
# another write may set to a Class value: while the Hash's value is still
# being typed the local reads as a Class, and the call must still reach the
# ConditionVariable's own wait. A Class value with no wait raises
# NoMethodError, and Process raises CRuby's TypeError for its Mutex
# argument. The timed wait's answer is not printed.
def wait_on(slots, lock)
  lock.synchronize do
    cv = slots["cv"]
    cv = Class.new unless ARGV.size < 100
    cv.wait(lock, 0.01)
    :waited
  end
end

p wait_on({ "cv" => ConditionVariable.new, "count" => 1 }, Mutex.new)
begin
  wait_on({ "cv" => Process, "count" => 1 }, Mutex.new)
rescue TypeError => e
  p e.message
end
begin
  wait_on({ "cv" => String, "count" => 1 }, Mutex.new)
rescue NoMethodError => e
  p e.message
end
