# What a const_set of a computed name keeps: classes it names, containers a const_get changes,
# an object no constant holds, values set from threads and through a singleton class, a hook or a send.
module Reg; end
def nm(s) = s + ""
Reg.const_set(nm("List"), [1, 2])
Reg.const_set(nm("Map"), { a: 1 })
Reg.const_get(nm("List")) << "s"
Reg.const_get(nm("List"))[0] = :sym
p Reg.const_get(nm("List")), Reg.const_get(nm("Map"))
Reg.constants.each { |n| p [n, Reg.const_get(n)] }
p Reg.constants.map(&:to_s).sort, Reg.constants.include?(:List), Reg.constants.empty?
ks = [Reg]
ks.each { |k| p k.constants.size, k.const_get(nm("List")).size }
s = nm("a") * 3
Reg.const_set(nm("Str"), s)
s << "b"
p Reg.const_get(nm("Str")), Reg.const_get(nm("Str")).equal?(s)
r = Reg.const_set(nm("Ret"), 7)
p r + 1
Reg.const_set(nm("Fn"), ->(x) { x * 2 })
p Reg.const_get(nm("Fn")).call(4)
Reg.const_set(nm("Nil"), nil)
p Reg.const_get(nm("Nil")), Reg.const_defined?(nm("Nil"))
class Pt; attr_reader :x; def initialize(x) = @x = x; end
Reg.const_set(nm("Pt"), Pt.new(3))
p Reg.const_get(nm("Pt")).x
200.times { |i| Reg.const_set(nm("N#{i}"), "v#{i}" + "x") }
junk = 20000.times.map { |i| "j#{i}" }
p junk.size, (0...200).all? { |i| Reg.const_get(nm("N#{i}")) == "v#{i}x" }
module Rag
  def self.add(n, v) = const_set(n, v)
  def self.all = constants.map { |n| const_get(n) }
end
class Sub1; def hi = "s1"; def self.make = new; end
class Sub2; def hi = "s2"; def self.make = new; end
class Miss
  def self.const_missing(n)
    const_set(n, "auto_#{n}")
  end
  def self.at(n) = const_get(n)
end
Rag.add(nm("S1"), Sub1)
Rag.add(nm("S2"), Sub2)
p Rag.all.map { |k| k.make.hi }, Rag.all.map(&:name)
x = nm("Lazy")
p Miss.const_get(x), Miss.const_get(x), Miss.constants
class Plug
  @all = {}
  class << self
    attr_reader :all
    def register(n, k)
      all[n] = const_set(n.capitalize, k)
    end
    def [](n) = const_get(n.capitalize)
  end
end
Plug.register("one", Sub1)
p Plug["one"].new.hi, Plug.all.keys, Plug.const_defined?(nm("One")), Plug.const_defined?(nm("Two"))
class Body
  %w[a b].map(&:upcase).each { |n| const_set("K#{n}", n * 2) }
  [1, 2].each { |i| const_set(:"N#{i}", i) }
  def get(n) = self.class.const_get(n)
end
p Body.new.get(nm("KA")), Body.new.get(nm("N2")), Body.constants.sort
ths = 4.times.map { |t| Thread.new { 50.times { |i| Rag.const_set("T#{t}x#{i}", "#{t}#{i}") } } }
ths.each(&:join)
p Rag.constants.size, Rag.const_get(nm("T3x49"))
module Mf
  module_function
  def put(n, v) = const_set(n, v)
end
p Mf.put(nm("Z"), 3), Mf.const_get(nm("Z"))
module Hold; end
Hold.send(:const_set, nm("Sent"), 1)
p Hold.send(:const_get, nm("Sent")), Hold.public_send(:const_defined?, nm("Sent"))
module Rig
  def self.add(name) = const_set(name, Class.new { def hi = "hi" })
end
def md(i) = "Made#{i}"
k = Rig.add(md(1))
p k, k.name, k.new.hi
p Rig.const_get(md(1)).new.hi
j = Rig.add(md(2))
p j.name, j == k, Rig.const_get(md(2)) == j
m = Module.new
Rig.const_set(md(3), m)
p m.name
