# A Queue, Mutex or ConditionVariable slot the program sets to nil before it
# holds one: each call on it while nil raises NoMethodError, as in CRuby,
# from a method body, a block and a local
class Q
  def initialize
    @q = nil
    @m = nil
    @cv = nil
  end
  def fill
    @q = Queue.new
    @m = Mutex.new
    @cv = ConditionVariable.new
  end
  def calls
    [
      -> { @q.size }, -> { @q.push(1) }, -> { @q.pop }, -> { @q << 2 }, -> { @q.empty? },
      -> { @q.clear }, -> { @q.close },
      -> { @m.synchronize { 1 } }, -> { @m.lock }, -> { @m.unlock }, -> { @m.owned? },
      -> { @m.try_lock }, -> { @m.locked? },
      -> { @cv.signal }, -> { @cv.broadcast }, -> { @cv.wait(@m) },
    ]
  end
end
o = Q.new
o.calls.each do |c|
  c.call
  p :no_raise
rescue NoMethodError => e
  p e.message
end
o.fill
q = Queue.new; q.push(5)
p o.calls[0].call, o.calls[4].call
def local(n)
  q = nil
  q = Queue.new if n > 0
  q.size
end
begin; local(0); rescue NoMethodError => e; p e.message; end
p local(1)

class W2
  def initialize = (@q = nil; @m = nil; @cv = nil)
  def go = (@q = Queue.new; @m = Mutex.new; @cv = ConditionVariable.new)
  def n = @q.size
  def put(x) = (@q << x; nil)
  def sync = @m.synchronize { 7 }
  def lk = (@m.lock; @m.unlock; :ok)
  def sig = (@cv.signal; :s)
end
w2 = W2.new
%i[n sync lk sig].each do |m|
  p w2.send(m)
rescue NoMethodError => e
  p e.message
end
begin; w2.put(1); rescue NoMethodError => e; p e.message; end
w2.go
p w2.n, w2.put(3), w2.n, w2.sync, w2.lk, w2.sig

# Thread#value on a nil held boxed (a local of several kinds, a parameter)
def try_value(t)
  r = yield
  puts "#{t}: #{r.class}"
rescue NoMethodError => e
  puts "#{t}: #{e.message}"
end
lv = [Thread.new { 1 }.join, nil][ARGV.size + 1]
try_value("local") { lv.value }
def pv(x) = x.value
try_value("param") { pv(nil) }
try_value("live") { pv(Thread.new { 3 }) }

# a slot every write of which stores a handle is no nil slot: it answers
class Filled
  def initialize = (@q = Queue.new; @m = Mutex.new; @r = Random.new(1))
  def go = [@q.size, @m.locked?, @r.seed]
end
p Filled.new.go

# every way a write can leave the slot nil: a subclass's write, a multiple
# assignment, an attribute writer, instance_variable_set, &&=, a
# constructor argument, a literal nil in initialize; and a call right
# after the slot's own nil test
class Base
  def initialize = @q = Queue.new
  def sz = @q.size
end
class Sub < Base
  def drop = @q = nil
end
xs = Sub.new
try_value("sub live") { xs.sz }
xs.drop
try_value("sub nil") { xs.sz }
class M
  def initialize = @m = Mutex.new
  def drop = (@m, @x = nil, 1)
  def lk = @m.locked?
end
xm = M.new
try_value("masgn live") { xm.lk }
xm.drop
try_value("masgn nil") { xm.lk }
class A
  attr_writer :r
  def initialize = @r = Random.new(5)
  def sd = @r.seed
end
xa = A.new
try_value("attr live") { xa.sd }
xa.r = nil
try_value("attr nil") { xa.sd }
class V2
  def initialize = @t = Thread.new { 1 }.join
  def al = @t.alive?
end
xv = V2.new
try_value("ivset live") { xv.al }
xv.instance_variable_set(:@t, nil)
try_value("ivset nil") { xv.al }
class O
  def initialize = @c = ConditionVariable.new
  def drop = @c &&= nil
  def sg = @c.signal.class
end
xo = O.new
try_value("andw live") { xo.sg }
xo.drop
try_value("andw nil") { xo.sg }
class F
  def initialize(x) = @f = x
  def al = @f.alive?
end
try_value("ctor fiber") { F.new(Fiber.new { 1 }).al }
try_value("ctor nil") { F.new(nil).al }
class IOh
  def initialize = @io = nil
  def open = @io = $stdout
  def fn = @io.fileno
end
xh = IOh.new
try_value("io nil first") { xh.fn }
xh.open
try_value("io set") { xh.fn }
class X2
  def initialize = @a = 1
end
X2.new.instance_variable_set(:@a, nil)
class Fz
  def initialize = @f = nil
  def go = (@f ||= Fiber.new { :done }; @f.resume)
  def stop = (@f.nil? || @f.resume == :done)
end
fz = Fz.new
p fz.stop, fz.go
# ||= is a write that may leave the slot nil too, where its value is nil
class OrW
  def put(x) = @t ||= x
  def al = @t.alive?
end
xr = OrW.new
xr.put(nil)
try_value("orw nil") { xr.al }
xr.put(Thread.new { 1 }.join)
try_value("orw live") { xr.al }
class OrR
  def initialize = @r = nil
  def put(x) = @r ||= x
  def sd = @r.seed
end
yr = OrR.new
yr.put(nil)
try_value("orw nil random") { yr.sd }
yr.put(Random.new(4))
try_value("orw live random") { yr.sd }
