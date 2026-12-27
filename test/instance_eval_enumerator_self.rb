# In an instance_eval or instance_exec block on an Enumerator, a Proc, a
# Method or a MatchData, a bare call is the receiver's.
def first(n = 0) = :main_first
def arity = :main_arity
def helper(x) = [:helper, x]

def try(name)
  puts "#{name}: #{yield.inspect}"
rescue => e
  puts "#{name}: #{e.class}: #{e.message}"
end

e = [3, 1, 2].each
try("size") { e.instance_eval { size } }
try("size()") { e.instance_eval { size() } }
try("map") { e.instance_eval { map { |x| x + size } } }
try("select") { e.instance_eval { select { |x| x > 1 } } }
try("self.select") { e.instance_eval { self.select { |x| x > 1 } } }
try("first") { e.instance_eval { [first, first(2)] } }
try("exec") { e.instance_exec(10) { |k| inject(k) { |a, b| a + b } } }
try("param") { e.instance_eval { |x| x.size + size } }
try("next") { e.instance_eval { [self.next, peek] } }
try("rewind") { e.instance_eval { rewind; peek } }
try("local") { n = 5; e.instance_eval { n + size } }
try("next value") { e.instance_eval { next 3 if size == 3; 4 } }
try("helper") { e.instance_eval { helper(size) } }
try("undefined") { e.instance_eval { nothing(1) } }
try("ivar") { e.instance_eval { @a } }
try("nested") { e.instance_eval { [1].instance_eval { size } + size } }
try("times") { 3.times.instance_eval { to_a } }
try("hash") { {a: 1}.each.instance_eval { first } }
try("generator") { Enumerator.new { |y| y << 1 << 2 }.instance_eval { take(1) } }
try("step") { 1.step(5, 2).instance_eval { size } }

try("proc") { proc { |x| x * 2 }.instance_eval { [call(3), arity] } }
try("lambda") { ->(x) { x }.instance_eval { [lambda?, arity] } }
try("method") { "ab".method(:upcase).instance_eval { [name, receiver, call] } }
try("match") { "xaby".match(/a(?<l>b)/).instance_eval { [pre_match, post_match, captures, self[:l]] } }
try("main") { [first, arity] }

class Holder
  def initialize = @e = [1, 2].each
  def go = @e.instance_eval { [size, self.next] }
  def size = 99
end
try("ivar receiver") { Holder.new.go }
