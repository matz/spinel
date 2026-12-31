def log(*events)
  seen = []
  tp = TracePoint.new(*events) do |t|
    next if t.self.equal?(tp)
    row = [t.event, t.lineno, t.method_id, t.callee_id, t.defined_class, t.self.class]
    row << t.return_value if %i[return b_return].include?(t.event)
    row << t.inspect.sub(__dir__, "").sub(File.dirname(__FILE__), "")
    seen << row
  end
  tp.enable
  yield
  tp.disable
  puts events.join(" ")
  seen.each { |row| p row }
end

class A
  attr_accessor :z

  def one(a, b = 2)
    c = a + b
    return c if a == 1
    c * 2
  end
  alias uno one

  def boom
    raise "x"
  end

  def self.sm = 3
  define_method(:dm) { |q| q.to_s }

  def y
    yield 1
  end

  def out
    [1, 2].each { |v| return v }
  end

  def thrown
    throw :t, 5
  end
end

class C < A
  def one(a) = super(a, 9)
end

a = A.new
log(:call, :return) do
  a.one(1)
  a.uno(5)
  A.sm
  a.boom rescue 0
  a.dm(4)
  a.y { |v| v }
  a.out
  catch(:t) { a.thrown }
  C.new.one(1)
end
log(:b_call, :b_return) do
  a.y { |v| v + 1 }
  a.y { |v| next 7 if v }
  [1].each { |q| q }
  a.dm(4)
end
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

t { TracePoint.new(:call) }
t { TracePoint.new(:foo) {} }
t { TracePoint.new(3) {} }
t { TracePoint.new("call") {}.enabled? }
tp = TracePoint.new(:call) do |x|
  next if x.path != __FILE__
  p x.binding.local_variables, x.parameters
  t { x.return_value }
  t { x.raised_exception }
end
t { tp.event }
t { tp.inspect }
t { tp.enabled? }
t { tp.enable { tp.inspect } }
t { tp.enabled? }

def foo(a, *r, k: 1) = a
def bar = 1
t { tp.enable { foo(1); 7 } }
t { tp.enable(target: method(:foo)) { bar; foo(1) } }
t { tp.enable(target: method(:puts)) }
t { tp.disable }
t { TracePoint.new(:call) { |x| raise "in hook" }.enable { foo 1 } }
t { TracePoint.new(:call) { |x| p x.method_id }.enable { foo 1 } }
t { r = TracePoint.trace(:return) { |x| p x.method_id if x.path == __FILE__ }; foo 1; r.disable }
t { n = []; TracePoint.new(:call) { |x| n << x.method_id; foo(1); TracePoint.allow_reentry { bar } if x.method_id == :foo }.enable { foo 1 }; n }
t { TracePoint.allow_reentry { } }
t { x = nil; TracePoint.new(:call) { |y| x = y }.enable { foo 1 }; x.path }

# another thread has events only for a TracePoint of every thread
n = []
one = TracePoint.new(:call) { |x| n << [:one, x.method_id] }
all = TracePoint.new(:call) { |x| n << [:all, x.method_id] if x.method_id == :bar }
one.enable { all.enable; Thread.new { bar }.join; bar; all.disable }
p n.reject { |w, m| m != :bar }

# a jump goes on after the events of the scopes that it leaves
def jump
  [1, 2, 3].each { |v| return v * 10 if v == 2 }
ensure
  bar
end
n = []
p TracePoint.new(:return, :b_return) { |x| n << [x.event, x.return_value] }.enable { jump }
p n

# A hook can pause in one fiber while another fiber runs a traced method.
def traced(a)
  a + 1
end
events = []
tp = TracePoint.new(:call, :return) do |t|
  next unless t.method_id == :traced
  events << [t.event, t.binding.local_variable_get(:a)]
  if t.event == :call && t.binding.local_variable_get(:a) == 1
    Fiber.yield :paused
    events << t.binding.local_variable_get(:a)
  end
end
tp.enable
f = Fiber.new { traced(1) }
p f.resume, traced(2), f.resume
tp.disable
p events
