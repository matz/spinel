# Repeated eval: a Binding keeps the variables its evals add, and a loop of
# evals does not grow the scopes or the parsed code
def shown
  p yield
rescue NameError, ArgumentError => e
  puts "#{e.class}: #{e.message[0, 60]}"
rescue SyntaxError => e
  puts e.class
end

def fresh
  a = 1
  binding
end

shown do
  b = fresh
  100_000.times { b.eval("a += 1") }
  [b.eval("a"), b.local_variables]
end
shown do
  b = fresh
  b.eval("x = 10")
  b.eval("y = x + a")
  1000.times { b.eval("x += 1"); b.eval("y") }
  [b.eval("[a, x, y]"), b.local_variables.sort]
end

# a Proc and a def that outlive their eval
shown do
  b = fresh
  get = b.eval("z = 5; -> { z += 1 }")
  b.eval("z = 100")
  [get.call, b.eval("z"), get.call]
end
shown do
  b = fresh
  same = Array.new(3) { b.eval("-> { a }") }
  b.eval("a = 7")
  [same.map(&:call), same.uniq.size]
end
shown do
  o = Object.new
  3.times { |i| o.instance_eval("def hi = :hi#{i % 2}") }
  [o.hi, 3.times.map { Class.new.class_eval("def x = 1; instance_method(:x)").name }]
end

# nested evals
shown do
  b = fresh
  100.times { b.eval("eval('n ||= 0'); eval('a += 1')") }
  [b.eval("a"), b.eval("eval('binding.eval(\"a\")')")]
end

shown do
  b = fresh
  b.local_variable_set(:w, 1)
  100.times { b.eval("w += 1") }
  [b.local_variable_get(:w), b.local_variables.sort]
end

# the same text under other selves, classes and names
S = Struct.new(:v)
shown { [S.new(1), S.new(2)].map { |s| 3.times.map { s.instance_eval("v + @v.to_i") } } }
class K1; C = 1; def read = C; end
class K2; C = 2; def read = C; end
shown { 2.times.flat_map { [K1, K2].map { |k| [k.class_eval("self::C"), k.new.instance_eval("read")] } } }
shown do
  u = 1
  first = eval("defined?(later)")
  later = 2
  [first, eval("defined?(later)"), eval("u + later")]
end
shown { [1, "one"].map { |v| 2.times.map { eval("v * 2") } } }

# an eval that raises
shown do
  b = fresh
  3.times.map do
    b.eval("t = a; raise ArgumentError, t.to_s")
  rescue ArgumentError => e
    e.message
  end
end
shown do
  2.times.map do
    eval("nope + 1")
  rescue NameError => e
    e.class
  end
end
shown do
  2.times.map do
    eval("1 +")
  rescue SyntaxError => e
    e.class
  end
end

# each eval has its own Regexp
shown do
  b = fresh
  ["/x/", "/x/o", "/x\#{1}/", "/x\#{1}/o"].map { |s| [b.eval(s).equal?(b.eval(s)), eval(s).equal?(eval(s))] }
end
shown { 2.times.map { eval("[1, 2].map { /x/ }.uniq(&:object_id).size") } }

# __FILE__ and __LINE__
shown { [1, 2, 1].map { |l| eval("[__FILE__, __LINE__]", nil, "f.rb", l) } }
shown { %w[a b a].map { |f| eval("[__FILE__, __LINE__]", nil, f) } }
shown { [eval("__LINE__"), eval("\n__LINE__"), fresh.eval("__FILE__ == __FILE__")] }
shown { 3.times.map { eval('s = +"a"; s << "b"') } }
shown { 3.times.map { |i| eval('"x#{i}" =~ /x(\d)/o; $1') } }
shown { 3.times.map { eval("[1, 2].map { _1 * 2 }") } }

# memory does not grow with the count
rss = -> { `ps -o rss= -p #{Process.pid}`.to_i }
shown do
  b = fresh
  before = rss.()
  raise ArgumentError, "ps gave no number" unless before > 0
  20_000.times { b.eval("a + [1, 2].sum { _1 }") ; eval("'x' =~ /x/") }
  after = rss.()
  after > 0 && after - before < 100_000
end
