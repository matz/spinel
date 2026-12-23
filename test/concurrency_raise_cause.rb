# Fiber#raise(cause:) and Thread#raise(cause:) (Ruby 4.0)
def check(label)
  p [label, yield]
rescue Exception => e
  p [label, e.class.name, e.message]
end

check(:fiber_class_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    f.raise(RuntimeError, "outer", cause: ArgumentError.new("inner"))
  rescue RuntimeError => e
    [e.message, e.cause.class.name, e.cause.message]
  end
end

check(:fiber_msg_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    f.raise("outer", cause: ArgumentError.new("inner"))
  rescue RuntimeError => e
    [e.message, e.cause.class.name, e.cause.message]
  end
end

check(:fiber_obj_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    f.raise(RuntimeError.new("outer"), cause: ArgumentError.new("inner"))
  rescue RuntimeError => e
    [e.message, e.cause.class.name, e.cause.message]
  end
end

check(:fiber_caller_rescue_implicit) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    raise "caller_err"
  rescue
    begin
      f.raise("from_rescue")
    rescue RuntimeError => e
      [e.message, e.cause.message]
    end
  end
end

check(:fiber_caller_rescue_cause_nil) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    raise "caller_err"
  rescue
    begin
      f.raise("from_rescue", cause: nil)
    rescue RuntimeError => e
      [e.message, e.cause]
    end
  end
end

check(:fiber_target_rescue_no_cause) do
  f = Fiber.new do
    begin
      raise "target_err"
    rescue
      Fiber.yield
    end
  end
  f.resume
  begin
    f.raise("injected")
  rescue RuntimeError => e
    [e.message, e.cause]
  end
end

check(:fiber_only_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  f.raise(cause: ArgumentError.new("x"))
end

check(:fiber_bad_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  f.raise("msg", cause: 123)
end

check(:fiber_circular_cause) do
  f = Fiber.new { Fiber.yield }
  f.resume
  begin
    raise "a"
  rescue => a
    begin
      raise "b"
    rescue => b
      f.raise(a, cause: b)
    end
  end
end

check(:thread_class_cause) do
  q = Queue.new
  th = Thread.new do
    q << 1
    sleep 5
  end
  th.report_on_exception = false
  q.pop
  sleep 0.02
  th.raise(RuntimeError, "touter", cause: ArgumentError.new("tinner"))
  begin
    th.join
  rescue RuntimeError => e
    [e.message, e.cause.class.name, e.cause.message]
  end
end

check(:thread_cause_nil) do
  q = Queue.new
  th = Thread.new do
    q << 1
    sleep 5
  end
  th.report_on_exception = false
  q.pop
  sleep 0.02
  begin
    raise "caller_err"
  rescue
    th.raise("touter", cause: nil)
  end
  begin
    th.join
  rescue RuntimeError => e
    [e.message, e.cause]
  end
end

check(:thread_only_cause) do
  q = Queue.new
  th = Thread.new do
    q << 1
    sleep 5
  end
  th.report_on_exception = false
  q.pop
  sleep 0.02
  begin
    th.raise(cause: ArgumentError.new("x"))
  ensure
    th.kill
    th.join
  end
end

# an exception with no cause of its own takes the caller's rescue's as it passes out of a Fiber, a Thread or an
# Enumerator; one that has a cause keeps it
def cz_show = (yield rescue p([$!.message, $!.cause&.message]))
def cz_outer = (begin; raise "outer"; rescue; cz_show { yield }; end)
def cz_boom(k)
  case k
  when 0 then raise "bare"
  when 1 then raise IOError, "with", cause: RuntimeError.new("own")
  else raise IOError, "none", cause: nil
  end
end
3.times do |k|
  cz_outer { Fiber.new { cz_boom(k) }.resume }
  cz_outer { Thread.new { Thread.current.report_on_exception = false; cz_boom(k) }.join }
  cz_outer { Thread.new { Thread.current.report_on_exception = false; cz_boom(k) }.value }
  cz_outer { e = Enumerator.new { |y| y << 1; cz_boom(k) }; e.next; e.next }
end

# cause: nil given to Fiber#raise or Thread#raise stays nil in the caller's rescue; a raise inside does not
def cz_nil(tag) = (begin; raise "outer"; rescue; begin; yield; rescue => e; p [tag, e.cause&.message]; end; end)
cz_nil(:fiber_raise) { f = Fiber.new { Fiber.yield }; f.resume; f.raise("x", cause: nil) }
cz_nil(:thread_raise) do
  th = Thread.new { Thread.current.report_on_exception = false; sleep }
  Thread.pass until th.status == "sleep"
  th.raise(IOError, cause: nil)
  th.join
end
cz_nil(:inside) { Fiber.new { Fiber.yield; raise IOError, "n", cause: nil }.tap(&:resume).resume }

# cause: beside a class runs the class's initialize
class CzError < StandardError
  attr_reader :x
  def initialize(m = "d")
    super("Cz:#{m}")
    @x = 42
  end
end
[nil, RuntimeError.new("c")].each do |c|
  f = Fiber.new { begin; Fiber.yield; rescue => e; p [e.message, e.x, e.cause&.message]; end }
  f.resume
  f.raise(CzError, cause: c)
  t = Thread.new { Thread.current.report_on_exception = false; sleep }
  Thread.pass until t.status == "sleep"
  t.raise(CzError, cause: c)
  begin; t.join; rescue => e; p [e.message, e.x, e.cause&.message]; end
end

# an exception named as its own cause, with none yet, keeps none in the caller's rescue
def cz_self
  own = IOError.new("own")
  f = Fiber.new { Fiber.yield }
  f.resume
  begin; raise "outer"; rescue; begin; f.raise(own, cause: own); rescue => e; p [e.message, e.cause&.message]; end; end
end
cz_self

# the cause: expression runs before the class builds the exception
$cz_cause = RuntimeError.new("first")
class CzSwap < StandardError
  def initialize(*) = ($cz_cause = RuntimeError.new("second"); super)
end
f = Fiber.new { begin; Fiber.yield; rescue CzSwap => e; p e.cause.message; end }
f.resume
f.raise(CzSwap, cause: $cz_cause)
$cz_cause = RuntimeError.new("first")
t = Thread.new { Thread.current.report_on_exception = false; sleep }
Thread.pass until t.status == "sleep"
t.raise(CzSwap, cause: $cz_cause)
begin; t.join; rescue CzSwap => e; p e.cause.message; end

# and it runs for a thread that has ended, which takes no exception
ran = []
done = Thread.new { }
done.join
p done.raise(CzSwap, cause: (ran << :cause; nil)), ran

# and one that has a cause is raised with none
def cz_self_caused
  own = begin; begin; raise "first"; rescue; raise IOError, "own"; end; rescue IOError => x; x; end
  f = Fiber.new { begin; Fiber.yield; rescue IOError => e; p [e.message, e.cause]; end }
  f.resume
  f.raise(own, cause: own)
end
cz_self_caused
