# new, freeze and dump of Queue, Enumerator and their subclasses, and one whose initialize calls no super
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.lines.first.to_s.chomp.gsub(/0x\h+/, "X")[0, 100]}"; end
  puts "#{l} #{r.inspect.gsub(/0x\h+/, "X")[0, 120]}"
end
class Q1 < Queue; end
class Q2 < SizedQueue; end
class E1 < Enumerator; end
class F1 < Fiber; end
class M1 < Mutex; end
class C1 < ConditionVariable; end
class T1 < Thread; end
t("q args") { Q1.new(1, 2) }
t("q arr") { Q1.new([1, 2]).size }
t("q arr2") { Q1.new([1], 2) }
t("q bad") { Q1.new(5) }
t("q range") { Q1.new(1..3).size }
t("q nil") { Q1.new(nil) }
t("q kw") { Q1.new(a: 1).size }
t("sq none") { Q2.new }
t("sq 0") { Q2.new(0) }
t("sq neg") { Q2.new(-1) }
t("sq 2") { Q2.new(2).max }
t("sq args") { Q2.new(2, 3) }
t("sq str") { Q2.new("a") }
t("sq flt") { Q2.new(2.7).max }
t("m args") { M1.new(1) }
t("f args") { F1.new(1) { 2 }.resume }
t("f noblk") { F1.new }
t("e new") { E1.new { |y| y << 1 << 2 }.to_a }
t("e new size") { E1.new(3) { |y| y << 1 }.size }
t("e cls") { E1.new { |y| y << 1 }.class }
t("e next") { x = E1.new { |y| y << 1; y << 2 }; [x.next, x.next] }
t("e noblk") { E1.new }
t("e with") { E1.new { |y| y << 1 }.with_index(1).to_a }
t("e args") { E1.new(1, 2) { } }
class E2 < Enumerator; def initialize(a) = super() { |y| a.each { |x| y << x * 2 } }; def two = first(2); end
t("e sub") { x = E2.new([1, 2, 3]); [x.to_a, x.two, x.class, x.size, x.lazy.map { it + 1 }.to_a] }
class Qn < Queue; def initialize = @a = 1; attr_reader :a; end
class Sn < SizedQueue; def initialize = @a = 1; end
class Mn < Mutex; def initialize = @a = 1; end
class Fn < Fiber; def initialize = @a = 1; end
class En < Enumerator; def initialize = @a = 1; end
%i[empty? size push pop close closed? num_waiting clear a inspect].each { |m| t("qn #{m}") { m == :push ? Qn.new.push(1).class : m == :pop ? Qn.new.pop(true) : Qn.new.send(m) } }
%i[empty? size push max close pop].each { |m| t("sn #{m}") { m == :push ? Sn.new.push(1).class : m == :pop ? Sn.new.pop(true) : Sn.new.send(m) } }
%i[lock locked? try_lock synchronize].each { |m| t("mn #{m}") { m == :synchronize ? Mn.new.synchronize { 1 } : Mn.new.send(m).class } }
%i[resume alive?].each { |m| t("fn #{m}") { Fn.new.send(m) } }
%i[to_a next size].each { |m| t("en #{m}") { En.new.send(m) } }
class Qs < Queue; def initialize(x) = (super(); @x = x); attr_reader :x; end
t("qs") { q = Qs.new(7); q << 1; [q.x, q.pop] }
class Qa < Queue; def initialize(*) = super; end
t("qa") { [Qa.new.size, Qa.new([1, 2]).size, (Qa.new(1, 2) rescue $!.message)] }
[Q1, Q2, M1, F1].each { |k| t("marshal #{k}") { Marshal.dump(k == Q2 ? k.new(1) : k == F1 ? k.new { } : k == T1 ? k.new { } : k == E1 ? [1].each : k.new) } }

t("marshal nest") { Marshal.dump([1, Q1.new]) }
t("dup q") { Q1.new([1]).dup.size }
t("clone q") { Q1.new([1]).clone.size }
t("freeze q") { Q1.new.freeze }
t("freeze q0") { Queue.new.freeze }
t("alloc") { Q1.allocate.size }
t("2i") { [2i.respond_to?(:floor), 2i.respond_to?(:ceil), 2i.respond_to?(:<), 2i.respond_to?(:truncate), 2i.respond_to?(:divmod), 2i.respond_to?(:%), 2i.respond_to?(:positive?), 2i.respond_to?(:step), 2i.respond_to?(:abs)] }
[1i, 1r, 1.5, 1, 2**70].each { |x| t("rt #{x.class} #{x}") { (Numeric.instance_methods + Comparable.instance_methods + x.class.instance_methods(false)).uniq.sort.reject { |m| x.respond_to?(m) } } }
p (Numeric.instance_methods + Comparable.instance_methods).uniq.reject { |m| 1i.respond_to?(m) }.sort
[:floor, :ceil, :%, :<, :step].each { |m| t("2i #{m}") { 2i.send(m, *([1] if %i[% <].include?(m))) } }
# a subclass with a marshal_dump of its own, max of a Queue that is not initialized, and the to_a of the items
class Dumped < Queue; def marshal_dump = [size]; def marshal_load(a) = @n = a; attr_reader :n; end
class Under < Queue; def _dump(_) = "x"; def self._load(s) = new; end
d = Dumped.new
d << 1 << 2
p Marshal.load(Marshal.dump(d)).n, Marshal.load(Marshal.dump([d]))[0].class
begin
  Marshal.dump(Under.new)
rescue TypeError => e
  puts e.message
end
class Bare < Queue; def initialize = nil; end
class BareSized < SizedQueue; def initialize = nil; end
p BareSized.new.max
[Bare.new, Bare.allocate, Dumped.new].each do |q|
  [-> { q.max }, -> { q.max = 3 }].each do |l|
    p l.call
  rescue NoMethodError => e
    puts e.message
  rescue TypeError => e
    puts e.message.sub(/0x\h+/, "")
  end
end
class Each; include Enumerable; def each = (yield 1; yield 2); end
[[1, 2].each, Each.new, Struct.new(:a, :b).new(3, 4), "a\nb\n".each_line, 1..3, { a: 1 }, (1..4).lazy.map { |x| x * 2 }, [5].each_with_index].each do |i|
  q = Queue.new(i)
  p Array.new(q.size) { q.pop }
end
[1, "a", :b, Object.new].each do |i|
  Queue.new(i)
rescue TypeError => e
  puts e.message
end
