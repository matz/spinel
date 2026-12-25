# Fiber#raise and Thread#raise take what Kernel#raise takes: a splat of any length,
# keywords, a message for the class's own initialize; any other value is a TypeError
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue Exception => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class CE < StandardError; end
class DE < StandardError
  attr_reader :data
  def initialize(data = nil) = @data = data
end
def nf
  f = Fiber.new { Fiber.yield }
  f.resume
  f
end
t(:none) { nf.raise }
t(:str) { nf.raise "boom" }
t(:cls) { nf.raise CE }
t(:clsmsg) { nf.raise CE, "msg" }
t(:int) { nf.raise 100 }
t(:bad) { nf.raise "x", ["foo"] }
t(:kw) { begin; nf.raise(DE, {data: 42}); rescue DE => e; e.data; end }
t(:unborn) { Fiber.new { 1 }.raise "x" }
t(:rescued) { f = Fiber.new { begin; Fiber.yield; rescue => e; [:in, e.message]; end }; f.resume; f.raise "y" }
module Obj
  def self.raise(*args, **kw, &b)
    f = Fiber.new { Fiber.yield }
    f.resume
    f.raise(*args, **kw, &b)
  end
end
t(:m_none) { Obj.raise }
t(:m_cls) { Obj.raise CE }
t(:m_msg) { Obj.raise CE, "m" }
t(:m_int) { Obj.raise 100 }
class Other; def raise(*a) = a; end
t(:other) { Other.new.raise(1) }
def spl(*args)
  f = Fiber.new { Fiber.yield }
  f.resume
  f.raise(*args)
end
t(:spl0) { spl }
t(:spl2) { spl CE, "m" }
def th(*args)
  t = Thread.new { sleep }
  t.report_on_exception = false
  Thread.pass until t.stop?
  t.raise(*args)
  t.join
end
t(:th1) { th CE }
t(:th2) { th CE, "tm" }
t(:thint) { th 5 }
c = begin; raise "why"; rescue => e; e; end
t(:cause) { begin; Obj.raise(CE, "m", cause: c); rescue CE => e; e.cause.message; end }
# (keywords beside cause:, and a class only the run time knows)
class DK < StandardError
  attr_reader :data
  def initialize(data) = @data = data
end
def rkw(*a, **k)
  f = Fiber.new { Fiber.yield }
  f.resume
  f.raise(*a, **k)
end
c = begin; raise "why"; rescue => e; e; end
begin; rkw(DK, data: 42, cause: c); rescue DK => e; p e.data, e.cause; end
begin; rkw(DK, data: 42); rescue DK => e; p e.data, e.cause; end
begin; rkw(RuntimeError, "m", cause: c); rescue => e; p e, e.cause; end
# (no exception is made for a thread that has ended)
class Loud < StandardError
  def initialize(m) = (puts "made"; super)
end
def late(t, k, m) = t.raise(k, m)
ended = Thread.new { 1 }
ended.join
p late(ended, [Loud, 1][0], "m")
