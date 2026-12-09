require "monitor"

# 1. Mutex#try_lock: uncontended, self-locked, Fiber ownership, Monitor reentrancy, 4-thread contention
m = Mutex.new
puts "mutex_uncontended=#{m.try_lock},#{m.owned?},#{m.try_lock}"
m.unlock
puts "mutex_after_unlock=#{m.locked?},#{m.owned?}"

# Inside Fibers on the same thread
f_owner = Fiber.new do
  r1 = m.try_lock
  Fiber.yield r1
  m.unlock
  :unlocked
end
puts "fiber_owner_lock=#{f_owner.resume}"
f_other = Fiber.new { m.try_lock }
puts "fiber_other_trylock_while_held=#{f_other.resume}"
puts "fiber_owner_unlock=#{f_owner.resume}"
f_after = Fiber.new do
  got = m.try_lock
  m.unlock if got
  got
end
puts "fiber_other_trylock_after_unlock=#{f_after.resume}"

# Monitor reentrant try_enter across same fiber and sibling fiber
mon = Monitor.new
puts "mon_reenter=#{mon.try_enter},#{mon.try_enter},#{mon.mon_owned?}"
f_mon_other = Fiber.new { mon.try_enter }
puts "mon_other_fiber=#{f_mon_other.resume}"
mon.exit
puts "mon_still_owned=#{mon.mon_owned?}"
mon.exit
puts "mon_released=#{mon.mon_owned?}"

# 4-thread contended Mutex#try_lock mutual exclusion
shared = 0
in_cs = 0
overlap = false
cm = Mutex.new
threads = Array.new(4) do
  Thread.new do
    acquired = 0
    while acquired < 1000
      if cm.try_lock
        in_cs += 1
        overlap = true if in_cs != 1
        shared += 1
        in_cs -= 1
        cm.unlock
        acquired += 1
      else
        Thread.pass
      end
    end
  end
end
threads.each(&:join)
puts "contended_trylock=#{shared},#{overlap},#{cm.locked?}"

# 2. ConditionVariable#wait(m, 0): timeout 0, not-owned ThreadError, multi-threaded wait/signal
cv = ConditionVariable.new
cv_m = Mutex.new
not_owned_err = nil
begin
  cv.wait(cv_m, 0)
rescue ThreadError => e
  not_owned_err = e.class.name
end
puts "cv_wait0_not_owned=#{not_owned_err}"

cv_m.synchronize do
  r = cv.wait(cv_m, 0)
  puts "cv_wait0_owned=#{r.nil?},#{cv_m.owned?}"
end

# Multi-threaded wait/signal + wait(m, 0) handoff
cv_ready = false
cv_done = false
cv_t = Thread.new do
  cv_m.synchronize do
    cv_ready = true
    cv.signal
    cv.wait(cv_m) until cv_done
  end
  :signaled
end
cv_m.synchronize do
  cv.wait(cv_m) until cv_ready
  # Non-blocking wait(m, 0) releases and re-acquires cleanly while partner is parked on cv
  cv.wait(cv_m, 0)
  cv_done = true
  cv.signal
end
puts "cv_mt=#{cv_t.value},#{cv_m.locked?}"

# 3. Queue wrap-around + multiple doublings + GC scan of wrapped ring buffer
q = Queue.new
6.times { |i| q.push(i) }
popped_init = Array.new(4) { q.pop }
100.times { |i| q.push(6 + i) }
rest = Array.new(102) { q.pop }
expected = (0...106).to_a
puts "queue_wrap_grow=#{(popped_init + rest) == expected},#{q.empty?}"

# Wrapped queue holding heap objects across GC.start
q_obj = Queue.new
6.times { |i| q_obj.push("init_#{i}") }
4.times { q_obj.pop }
40.times { |i| q_obj.push(["item", i, "s_#{i}"]) }
GC.start
items = Array.new(42) { q_obj.pop }
puts "queue_gc_wrap=#{items[0]},#{items[1]},#{items[2].inspect},#{items[41].inspect}"

# SizedQueue wrap-around, non-blocking errors, max=, clear, close
sq = SizedQueue.new(4)
3.times { |i| sq.push(i) }
sq_head = [sq.pop, sq.pop]
3.times { |i| sq.push(10 + i) }
sq_full_err = nil
begin
  sq.push(99, true)
rescue ThreadError => e
  sq_full_err = e.class.name
end
sq.max = 10
6.times { |i| sq.push(20 + i) }
sq_all = sq_head + Array.new(sq.size) { sq.pop }
sq_empty_err = nil
begin
  sq.pop(true)
rescue ThreadError => e
  sq_empty_err = e.class.name
end
sq.push(:x)
sq.clear
sq.close
puts "sized_queue=#{sq_all.inspect},#{sq_full_err},#{sq_empty_err},#{sq.empty?},#{sq.closed?}"

# 4. Thread.list enumeration across multiple live threads
tl_ready = Queue.new
tl_stop = Queue.new
tl_threads = Array.new(16) do
  Thread.new do
    tl_ready.push(1)
    tl_stop.pop
  end
end
16.times { tl_ready.pop }
list1 = Thread.list
has_main = list1.include?(Thread.main)
all_present = tl_threads.all? { |t| list1.include?(t) }
unique_count = list1.uniq.size == list1.size
16.times { tl_stop.push(1) }
tl_threads.each(&:join)
list2 = Thread.list
none_left = tl_threads.none? { |t| list2.include?(t) }
puts "thread_list=#{has_main},#{all_present},#{unique_count},#{none_left},#{list1.size >= 17}"

# 5. Fiber storage inheritance for 0, 1, 8, 9, 50 keys + copy-on-inherit isolation + GC survival
[0, 1, 8, 9, 50].each do |n|
  keys = Array.new(n) { |i| :"k_#{n}_#{i}" }
  keys.each_with_index { |k, i| Fiber[k] = "val_#{n}_#{i}" }
  child_ok = false
  f = Fiber.new do
    GC.start
    ok = true
    keys.each_with_index do |k, i|
      ok = false if Fiber[k] != "val_#{n}_#{i}"
    end
    # Mutate child storage and add a new key; parent must not see either
    Fiber[keys[0]] = "child_changed" if n > 0
    Fiber[:child_only] = "secret"
    Fiber.yield ok
    # Parent mutation after creation must not leak into child
    (n == 0 || Fiber[keys[0]] == "child_changed") && Fiber[:parent_after].nil?
  end
  r1 = f.resume
  Fiber[keys[0]] = "parent_changed" if n > 0
  Fiber[:parent_after] = "later"
  r2 = f.resume
  parent_isolated = Fiber[:child_only].nil? && (n == 0 || Fiber[keys[0]] == "parent_changed")
  # Also check Thread inheritance isolation
  t_ok = Thread.new do
    ok = (n == 0 || Fiber[keys[0]] == "parent_changed") && Fiber[:parent_after] == "later"
    Fiber[:thread_only] = "tval"
    ok
  end.value
  parent_thread_isolated = Fiber[:thread_only].nil?
  # Clean up keys
  keys.each { |k| Fiber[k] = nil }
  Fiber[:parent_after] = nil
  puts "fiber_storage_#{n}=#{r1},#{r2},#{parent_isolated},#{t_ok},#{parent_thread_isolated}"
end

# 6. Multi-threaded Fiber.new + Enumerator + GC stress test + builtin ivar survival
iv_objs = Array.new(30) do |i|
  s = +"str_#{i}"
  s.instance_variable_set(:@tag, "tag_#{i}")
  s
end

stress_threads = Array.new(4) do |tid|
  Thread.new do
    acc = 0
    40.times do |j|
      f = Fiber.new do
        x = "t#{tid}_#{j}"
        Fiber.yield x.length
        j + 1
      end
      acc += f.resume
      acc += f.resume
      enum_obj = Enumerator.new do |y|
        y << j
        y << (j + 1)
      end
      acc += enum_obj.next + enum_obj.next
      GC.start if j % 10 == 0
    end
    acc
  end
end
stress_results = stress_threads.map(&:value)
GC.start
iv_ok_small = iv_objs.each_with_index.all? { |s, i| s.instance_variable_get(:@tag) == "tag_#{i}" }
iv_large = Array.new(280) do |i|
  s = +"big_#{i}"
  s.instance_variable_set(:@tag, "btag_#{i}")
  s
end
GC.start
iv_ok_large = iv_large.each_with_index.all? { |s, i| s.instance_variable_get(:@tag) == "btag_#{i}" }
puts "mt_fiber_gc_stress=#{stress_results.inspect},#{iv_ok_small},#{iv_ok_large}"
