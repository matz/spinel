# Ractor: the main one is the only one
p defined?(Ractor), Ractor.current == Ractor.main, Ractor.main?, Ractor.count
Ractor.current[:a] = 1
p Ractor.current[:a], Ractor[:a], Ractor.current["a"], Ractor.current[:b]
config = { "list" => [+"a", [+"b"]], sym: Struct.new(:x).new(+"s") }
p Ractor.shareable?(config), Ractor.make_shareable(config).equal?(config), Ractor.shareable?(config)
p config.frozen?, config["list"][1][0].frozen?, config[:sym].x.frozen?
p Ractor.shareable?(1), Ractor.shareable?(:a), Ractor.shareable?(String), Ractor.shareable?(+"x"), Ractor.shareable?("x".freeze)
copy = Ractor.make_shareable(source = [+"q"], copy: true)
p copy.equal?(source), source.frozen?, copy.frozen?, copy
p Ractor.store_if_absent(:missing) { |v| [v] }
p Ractor.store_if_absent("missing") { raise }
Ractor[:x] = false
p Ractor.store_if_absent(:x) { raise }
p Thread.new { [Ractor.current.equal?(Ractor.main), Ractor[:a]] }.value
begin
  Ractor[1]
rescue TypeError => e
  puts e.message
end
cycle = []
cycle << cycle << +"a"
cycle.freeze
p Ractor.shareable?(cycle)
Ractor.make_shareable(cycle)
p Ractor.shareable?(cycle), cycle[1].frozen?
box = Struct.new(:item).new(+"a").freeze
p Ractor.shareable?(box), Ractor.shareable?(Ractor.make_shareable(box))
data = Hash.new(+"default")
p Ractor.make_shareable(data).default.frozen?
# one lock for store_if_absent: two threads get the same value of a key
gate, inside = Queue.new, Queue.new
first = Thread.new { Ractor.store_if_absent(:slow) { inside << 1; gate.pop; Object.new } }
inside.pop
second = Thread.new { Ractor.store_if_absent(:slow) { Object.new } }
other = Thread.new { Ractor.store_if_absent(:other) { 2 } }
p second.join(0.1), other.join(0.1), Ractor.store_if_absent(:x) { raise }
gate << 1
p first.join(5).value.equal?(second.join(5).value), Ractor[:slow].equal?(first.value), other.join(5).value
# as in CRuby, a block cannot store another absent key
begin
  Ractor.store_if_absent(:outer) { Ractor.store_if_absent(:inner) { 1 } }
rescue ThreadError => e
  puts e.message
end
p Ractor[:outer], Ractor[:inner], Ractor.store_if_absent(:outer) { Ractor.store_if_absent(:x) { raise } }
begin
  Ractor.store_if_absent(:boom) { raise "no value" }
rescue RuntimeError => e
  puts e.message
end
p Ractor[:boom], Ractor.store_if_absent(:boom) { 3 }
# the walk reads what is stored: Range ends, Data members, and containers
# whose each the program overrides
quiet = ->(k) { Class.new(k) { def each = self } }
ends = Range.new(+"a", +"z")
item = Data.define(:item).new(+"x")
list = quiet.(Array)[+"l"]
hash = quiet.(Hash).new
hash[:k] = +"h"
pair = Struct.new(:a) { def each = self }.new(+"s")
graph = [ends, item, list, hash, pair]
p graph.map { |o| Ractor.shareable?(o.freeze) }
Ractor.make_shareable(graph)
p graph.map { |o| Ractor.shareable?(o) }, ends.begin.frozen?, ends.end.frozen?, item.item.frozen?
# objects that a freeze cannot make shareable
require "monitor"
others = [Thread.current, Thread::Mutex.new, Thread::Queue.new, Thread::SizedQueue.new(1), Fiber.new { },
          binding, [1].each, Random.new, Monitor.new]
others.each do |o|
  begin
    Ractor.make_shareable([o])
  rescue Ractor::Error => e
    puts "#{o.class}: #{e.message[0, 33]}"
  end
end
p Ractor.shareable?(Thread.current), Ractor.shareable?(Thread::Mutex.new.freeze)
begin
  Ractor.make_shareable(Class.new { def freeze = self }.new)
rescue Ractor::Error => e
  puts e.message
end
p Ractor.shareable?(Class.new { def frozen? = true }.new)
# the object is frozen before the walk: what its freeze builds is walked
memo = Class.new do
  def initialize(s) = @s = s
  def key = @key ||= [@s.dup]
  def freeze
    key
    super
  end
end
n = Ractor.make_shareable(memo.new(+"a"))
p n.frozen?, n.key.frozen?, n.key[0].frozen?, Ractor.shareable?(n)
list = [+"a", Thread.current]
begin
  Ractor.make_shareable(list)
rescue RuntimeError => e
  p e.class, list.frozen?
end
# the walk reads the instance variables through Kernel
hidden = Class.new do
  def initialize = @v = +"v"
  def instance_variables = []
  def instance_variable_get(_) = nil
  def is_a?(_) = false
  def value = @v
end
h = hidden.new
p Ractor.shareable?(h.freeze)
p Ractor.make_shareable(h).value.frozen?, Ractor.shareable?(h)

# a key converts by to_str, and a subclass of String by its contents
class OtherSym < String
  def to_sym = :other
end

class StrKey
  def to_str = "cache"
end

Ractor[OtherSym.new("cache")] = 7
p Ractor[:cache], Ractor[StrKey.new], Ractor.current[StrKey.new]
p Ractor.store_if_absent(StrKey.new) { 9 }

# a Method is shareable once make_shareable took it, which needs a receiver
# that is shareable already
class Greeter
  attr_accessor :hook
  def hi = 1
end

m = 1.method(:to_s).freeze
p Ractor.shareable?(m), Ractor.shareable?([m].freeze)
p Ractor.make_shareable(m).equal?(m), Ractor.shareable?(m), Ractor.shareable?([m].freeze)
p Ractor.shareable?(m.dup), Ractor.shareable?(1.method(:to_s).freeze)
um = Greeter.instance_method(:hi)
p Ractor.shareable?(um.freeze), Ractor.shareable?(Ractor.make_shareable(um))
g = Greeter.new
held = [g.method(:hi), g]
begin
  Ractor.make_shareable(held)
rescue Ractor::Error => e
  puts e.message[/\A.*for /], e.message[/because.*/]
end
p held[0].frozen?, g.frozen?
p Ractor.shareable?(Ractor.make_shareable([g, g.method(:hi)])), g.frozen?
loop_held = Greeter.new
loop_held.hook = loop_held.method(:hi)
begin
  Ractor.make_shareable(loop_held)
rescue Ractor::Error
  p Ractor.shareable?(loop_held)
end
