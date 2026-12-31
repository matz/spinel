# Time intervals (divmod) and float timeouts (to_f) on wait/sleep/join/queue calls.
require "bigdecimal"
require "socket"

class DivOnly
  def initialize(r) = @r = r
  def divmod(_) = @r
end

class DivPriv
  private
  def divmod(_) = [0, 0.001]
end

class DivMiss
  def initialize(v) = @v = v
  def method_missing(m, *a) = @v.public_send(m, *a)
  def respond_to_missing?(m, _) = @v.respond_to?(m)
end

class DivMissFalse
  def method_missing(m, *a) = m == :divmod ? [0, 0.001] : super
  def respond_to_missing?(_, _) = false
end

class DivMissNoR
  def method_missing(m, *a) = m == :divmod ? [0, 0.001] : super
end

class DivBasic < BasicObject
  def method_missing(m, *a)
    return [0, 0.001] if m == :divmod
    return 0.001 if m == :to_f
    ::Kernel.raise(::NoMethodError, m.to_s)
  end
  def respond_to_missing?(m, _) = m == :divmod || m == :to_f
end

class DivToAry
  def divmod(_)
    o = Object.new
    def o.to_ary = [0, 0.001]
    o
  end
end

class DivNotToF
  def divmod(_) = [0, 0.001]
  def to_f = raise("to_f must not be called")
end

class MyNum < Numeric
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o
  def -(o) = @v - o
  def /(o) = @v / o
  def %(o) = @v % o
  def to_f = @v.to_f
end

class ToFOnly
  def initialize(r) = @r = r
  def to_f = @r
end

class ToFPriv
  private
  def to_f = 0.001
end

class ToFMissFalse
  def method_missing(m, *a) = m == :to_f ? 0.001 : super
  def respond_to_missing?(_, _) = false
end

class MyStr < String; end
class MyTime < Time; end
class MyMutex < Mutex; end
class MyQueue < Queue; end
class MySizedQueue < SizedQueue; end
class MyThread < Thread; end

def check(label)
  v = yield
  puts "#{label}: #{v.inspect}"
rescue StandardError, NoMethodError => e
  puts "#{label}: #{e.class}: #{e.message.gsub(/0x\h+/, "")}"
end

r, w = IO.pipe
srv = TCPServer.new("127.0.0.1", 0)
m = Mutex.new
mm = MyMutex.new
cv = ConditionVariable.new
q = Queue.new
mq = MyQueue.new
z = SizedQueue.new(1); z << 1
mz = MySizedQueue.new(1); mz << 1

# Time intervals via divmod
[
  [:dur, DivNotToF.new],
  [:miss, DivMiss.new(0.001)],
  [:priv, DivPriv.new],
  [:miss_f, DivMissFalse.new],
  [:miss_nor, DivMissNoR.new],
  [:basic, DivBasic.new],
  [:to_ary, DivToAry.new],
  [:bd, BigDecimal("0.001")],
  [:mynum, MyNum.new(0.001)],
  [:rat, 1r / 1000],
  [:rat_neg, -1r / 2],
  [:rat_big, Rational(2**100, 1)],
  [:neg0, -0.0],
  [:neg1, -1],
  [:big, 2**100],
  [:negbig, -2**100],
  [:nan, Float::NAN],
  [:neginf, -Float::INFINITY],
  [:str, "0.001"],
  [:mystr, MyStr.new("0.001")],
  [:time, Time.at(0)],
  [:mytime, MyTime.at(0)],
  [:cplx, Complex(0, 0)],
  [:obj, Object.new],
  [:bool, true],
  [:not_ary, DivOnly.new(3)],
  [:empty, DivOnly.new([])],
  [:one, DivOnly.new([0])],
  [:three, DivOnly.new([0, 0.001, 9])],
  [:bad_q, DivOnly.new(["0", 0.001])],
  [:bad_r, DivOnly.new([0, Object.new])],
  [:div_neg, DivOnly.new([-1, 0.5])],
  [:div_nan, DivOnly.new([0, Float::NAN])],
  [:div_inf, DivOnly.new([Float::INFINITY, 0])],
  [:div_neginf, DivOnly.new([-Float::INFINITY, 0])],
  [:div_bigf, DivOnly.new([1.2345678901234567e19, 0])],
  [:div_big, DivOnly.new([2**100, 0])],
].each do |name, d|
  # (sleep answers the seconds of the clock it crossed, so 0.001 may answer 1)
  check("sleep #{name}") { sleep(d) <= 1 }
  check("select #{name}") { IO.select([r], nil, nil, d) }
  check("wait_r #{name}") { r.wait_readable(d) }
  check("wait_w #{name}") { w.wait_writable(d) ? 1 : 0 }
  check("wait #{name}") { r.wait(d) }
  check("sock #{name}") { srv.wait_readable(d) }
  check("msleep #{name}") { m.synchronize { m.sleep(d) } <= 1 }
  check("cv #{name}") { m.synchronize { cv.wait(m, d) } ? 1 : 0 }
end

# Subclass mutex + MonitorMixin::ConditionVariable + TCPSocket connect_timeout
check("my_msleep") { mm.synchronize { mm.sleep(DivMiss.new(0.001)) } <= 1 }
check("my_cv") { mm.synchronize { cv.wait(mm, DivMiss.new(0.001)) } }
mon = Monitor.new
mcv = mon.new_cond
check("mon_cv") { mon.synchronize { mcv.wait(DivMiss.new(0.001)) } }
check("tcp_ct") do
  s = TCPSocket.new("127.0.0.1", srv.addr[1], connect_timeout: DivMiss.new(1))
  c = srv.accept
  s.close; c.close
  :ok
end

# +Infinity: allowed by IO.select, RangeError elsewhere
check("select +inf") { IO.select(nil, [w], nil, Float::INFINITY) ? 1 : 0 }
check("sleep +inf") { sleep(Float::INFINITY) }
check("wait_w +inf") { w.wait_writable(Float::INFINITY) }
check("msleep +inf") { m.synchronize { m.sleep(Float::INFINITY) } }
check("cv +inf") { m.synchronize { cv.wait(m, Float::INFINITY) } }

# Precedence of IO/Mutex checks vs interval conversion
check("ro wait_w") { r.wait_writable(Object.new) }
check("wait nil") { r.wait(nil) }
r2, w2 = IO.pipe; r2.close; w2.close
check("closed wait_r") { r2.wait_readable(Object.new) }
check("closed wait_w") { w2.wait_writable(Object.new) }
check("closed wait") { r2.wait(Object.new) }
check("unowned msleep") { m.sleep(Object.new) }
check("unowned cv") { cv.wait(m, Object.new) }

# Buffered readiness returns before converting timeout on wait_readable, wait_priority, and masked wait
rbuf, wbuf = IO.pipe
wbuf.write("ab")
rbuf.getc
check("buf wait_r") { rbuf.wait_readable(Object.new) }
check("buf wait_p") { rbuf.wait_priority(Object.new) }
check("buf wait_m") { rbuf.wait(IO::READABLE, Object.new) }
check("buf wait_mp") { rbuf.wait(IO::PRIORITY, Object.new) }
check("buf wait_s") { rbuf.wait(:r, Object.new) }
rbuf.close; wbuf.close

# Float timeouts via to_f (Thread#join, Queue#pop, SizedQueue#push)
[
  [:tof, ToFOnly.new(0.001)],
  [:miss, DivMiss.new(0.001)],
  [:priv, ToFPriv.new],
  [:miss_f, ToFMissFalse.new],
  [:basic, DivBasic.new],
  [:bd, BigDecimal("0.001")],
  [:mynum, MyNum.new(0.001)],
  [:rat, 1r / 1000],
  [:cplx0, Complex(0, 0)],
  [:cplx1, Complex(0, 1)],
  [:neg, -1],
  [:zero, 0],
  [:nan, Float::NAN],
  [:neginf, -Float::INFINITY],
  [:bad_int, ToFOnly.new(1)],
  [:bad_str, ToFOnly.new("1")],
  [:bad_nil, ToFOnly.new(nil)],
  [:str, "0.001"],
  [:mystr, MyStr.new("0.001")],
  [:t, true],
  [:f, false],
  [:sym, :a],
  [:obj, Object.new],
  [:ary, [1]],
  [:cls, BasicObject],
].each do |name, d|
  check("join #{name}") do
    if name == :nan
      th = Thread.new {}
      th.join
      th.join(d) ? 1 : 0
    else
      gate = Queue.new
      th = Thread.new { gate.pop }
      begin
        th.join(d) ? 1 : 0
      ensure
        gate.push(:go)
        th.join
      end
    end
  end
  check("pop #{name}") do
    if name == :nan
      q2 = Queue.new
      q2.push(:ok)
      q2.pop(timeout: d)
    else
      q.pop(timeout: d)
    end
  end
  check("push #{name}") do
    if name == :nan
      z2 = SizedQueue.new(1)
      z2.push(1, timeout: d)
      z2.size
    else
      z.push(1, timeout: d)
    end
  end
end

# Thread#join(nil), Thread#join(Time.now), Thread subclass, sleep(nil)
check("join nil") { Thread.new { sleep 0.01 }.join(nil) ? 1 : 0 }
check("join time") { Thread.new { sleep 0.01 }.join(Time.now) ? 1 : 0 }
check("join big") { Thread.new { sleep 0.01 }.join(2**10000) ? 1 : 0 }
check("my_join") do
  gate = Queue.new
  th = MyThread.new { gate.pop }
  begin
    th.join(DivMiss.new(0.001)) ? 1 : 0
  ensure
    gate.push(:go)
    th.join
  end
end
check("my_pop") { mq.pop(timeout: DivMiss.new(0.001)) }
check("my_push") { mz.push(1, timeout: DivMiss.new(0.001)) }

t = Thread.new { sleep(nil) }
sleep 0.02
p [:sleep_nil, t.status]
t.kill
t.join

# Queue / SizedQueue argument & keyword combinations
check("pop nb+nil") { q.pop(true, timeout: nil) }
check("pop nb+false") { q.pop(true, timeout: false) }
check("pop f+false") { q.pop(false, timeout: false) }
check("pop nb+obj") { q.pop(true, timeout: Object.new) }
check("pop f+dur") { q.pop(false, timeout: DivMiss.new(0.001)) }
check("pop bad_kw") { q.pop(foo: 1) }
check("push nb") { z.push(1, true) }
check("push nb+nil") { z.push(1, true, timeout: nil) }
check("push nb+false") { z.push(1, true, timeout: false) }
check("push f+false") { z.push(1, false, timeout: false) }
check("push nb+obj") { z.push(1, true, timeout: Object.new) }
check("push f+dur") { z.push(1, false, timeout: DivMiss.new(0.001)) }
check("push bad_kw") { z.push(1, foo: 1) }
check("q push hash_kw") { q.push(a: 1); q.pop }
check("q push 2") { q.push(1, true) }
check("q push kw") { q.push(1, timeout: 0.001) }

# Finite floats >= 2^63 raise RangeError; +Infinity stays accepted by IO.select
check("select 1e20") { IO.select(nil, nil, nil, 1e20) }
check("sleep 1e20") { sleep(1e20) }
check("select +inf ready") { IO.select(nil, [w], nil, Float::INFINITY)&.map(&:size) }

# Nonlocal return inside divmod / to_ary / to_int / to_f propagates without waiting or mutating state
class NonlocalInterval
  def initialize(&b) = @b = b
  def divmod(_) = @b.call
end
class NonlocalAry
  def initialize(&b) = @b = b
  def divmod(_) = self
  def to_ary = @b.call
end
class NonlocalToF
  def initialize(&b) = @b = b
  def to_f = @b.call
end
class NonlocalToInt
  def initialize(&b) = @b = b
  def to_int = @b.call
end

def nonlocal_interval_check(label)
  yield(NonlocalInterval.new { return [label, :done] })
  [label, :fell_through]
end
def nonlocal_ary_check(label)
  yield(NonlocalAry.new { return [label, :done] })
  [label, :fell_through]
end
def nonlocal_tof_check(label)
  yield(NonlocalToF.new { return [label, :done] })
  [label, :fell_through]
end
def nonlocal_toint_check(label)
  yield(NonlocalToInt.new { return [label, :done] })
  [label, :fell_through]
end

mx_nl = Mutex.new
cv_nl = ConditionVariable.new
th_nl = Thread.new { sleep 5 }
q_nl = Queue.new
q_nl.push(:keep)
sq_nl = SizedQueue.new(1)
sq_nl.push(:full)

p nonlocal_sleep: nonlocal_interval_check(:sleep) { |iv| sleep(iv) }
p nonlocal_ary: nonlocal_ary_check(:sleep_ary) { |iv| sleep(iv) }
p nonlocal_select: nonlocal_interval_check(:select) { |iv| IO.select(nil, nil, nil, iv) }
p nonlocal_wait: nonlocal_interval_check(:wait) { |iv| r.wait_readable(iv) }
p nonlocal_wait_w: nonlocal_interval_check(:wait_w) { |iv| w.wait_writable(iv) }
p nonlocal_wait_toint: nonlocal_toint_check(:wait_toint) { |ev| w.wait(ev, 0.05) }
p nonlocal_mutex: mx_nl.synchronize { nonlocal_interval_check(:mutex) { |iv| mx_nl.sleep(iv) } }
p nonlocal_cv: mx_nl.synchronize { nonlocal_interval_check(:cv) { |iv| cv_nl.wait(mx_nl, iv) } }
p nonlocal_tcp: nonlocal_interval_check(:tcp) { |iv| TCPSocket.new("127.0.0.1", srv.addr[1], connect_timeout: iv) }
p nonlocal_join: nonlocal_tof_check(:join) { |tf| th_nl.join(tf) }
p nonlocal_pop: [nonlocal_tof_check(:pop) { |tf| q_nl.pop(timeout: tf) }, q_nl.size]
p nonlocal_push: [nonlocal_tof_check(:push) { |tf| sq_nl.push(:extra, timeout: tf) }, sq_nl.size]
th_nl.kill
th_nl.join

# Stateful to_int on masked IO#wait runs once
class StatefulEvents
  attr_reader :calls
  def initialize = @calls = 0
  def to_int
    @calls += 1
    @calls == 1 ? IO::WRITABLE : IO::READABLE
  end
end
se = StatefulEvents.new
p stateful_wait: [se.calls, w.wait(se, 0.05), se.calls]

r.close; w.close; srv.close
