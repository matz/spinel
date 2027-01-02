# An instance method gives its own object a method: `def self.m`, `class << self; def m`, define_singleton_method
class Gives
  def go(f)
    def self.x = 1 if f
    self
  end
  def val = (def self.y = 2)
  def each_go
    [1, 2].each { |i| define_singleton_method(:z) { 3 } if i == 2 }
  end
  def opens
    class << self
      def o1(a) = a + 1
      def o2 = o1(1)
    end
  end
end
a = Gives.new
p a.go(false).respond_to?(:x), a.go(true).x, a.val, a.y, a.opens, a.o2
a.each_go
p a.z
f = Gives.new.freeze
begin
  f.go(true)
rescue => e
  puts e.class, e.message.sub(/0x\h+/, "XX")
end
begin
  f.opens
rescue => e
  puts e.class
end
p f.respond_to?(:x)

# a class's own, a subclass's and an inherited method of the name
class Named
  def name = "base"
  def tag(x) = "t#{x}"
  def rename(s)
    @s = s
    def self.name = "own #{@s}"
    def self.tag(x) = x
  end
end
class Kid < Named
  def name = "kid"
end
class PlainKid < Named; end
all = [Named.new, Kid.new, PlainKid.new]
p all.map(&:name), all.map { |o| o.tag(1) }
all.each { |o| o.rename(o.class.name) }
p all.map(&:name), all.map { |o| o.tag(1) }
p Named.new.name, Kid.new.name, PlainKid.new.tag(3)
k = Kid.new
def k.other = name
k.rename("k")
p k.other, k.name

class Top
  def go
    def self.who = [:own, kind]
    self
  end
  def kind = :top
end
class Mid < Top
  def who = :mid
  def kind = :mid
end
class Low < Mid
  def who = [:low, super]
end
p Top.new.go.who, Mid.new.who, Mid.new.go.who, Low.new.who, Low.new.go.who
x = [Top.new.go, Mid.new, Low.new.go]
p x.map(&:who)

# its parameters, asked for and listed by name
class Adds
  def go
    def self.add(a, b = 2, *r, k: 0, &bl) = [a, b, r, k, bl&.call(a)]
    self
  end
end
a = Adds.new
n = :add
p a.respond_to?(n)
a.go
p a.add(1), a.add(1, 3, 4, k: 5) { |x| x * 2 }, a.send(:add, 7), a.public_send(n, 8), a.respond_to?(n)
m = a.method(:add)
p m.call(9), a.singleton_methods, a.methods(false)
begin
  Adds.new.add(1)
rescue NoMethodError => e
  puts e.message
end
begin
  Adds.new.send(n, 1)
rescue NoMethodError => e
  puts e.message
end

# instance variables only such a method uses
class Counts
  def go
    def self.count
      @only ||= 0
      @only += 1
    end
  end
end
a = Counts.new
a.go
a.count
p a.count, a.instance_variables, Counts.new.instance_variables
puts a.inspect.sub(/0x\h+/, "XX")
class Parts
  def start
    def self.add(s)
      @parts ||= []
      @parts << s
      @last = s * 2
      self
    end
    def self.all = [@parts.join("-"), @last]
    self
  end
end
bs = Array.new(200) { |i| Parts.new.start.add("a#{i}").add("b#{i}") }
plain = Array.new(200) { Parts.new }
p bs[0].all, bs[199].all, plain.count { |x| x.respond_to?(:add) }, bs.map(&:all).uniq.size

# beside method_missing, a module's method and Comparable, with a block
class Mm
  def method_missing(n, *a) = [:mm, n, a]
  def respond_to_missing?(n, p = false) = n == :zap
  def go
    def self.zap(x) = [:own, x]
    self
  end
end
m = Mm.new
p m.zap(1), m.go.zap(1), m.other, Mm.new.zap(2)
module Loud
  def say(x) = "loud #{x}"
end
class Says
  include Loud
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def go
    def self.say(x) = "own #{x} #{v}"
    self
  end
end
a, b = Says.new(1).go, Says.new(2)
p a.say(1), b.say(1), a < b, [b, a].min.say(2), a == Says.new(1), a.clamp(a, b).say(3)
class Tree
  attr_accessor :kids, :n
  def initialize(n)
    @n = n
    @kids = []
  end
  def leaf
    def self.walk
      yield @n
      @kids.each { |k| k.walk { |x| yield x } }
    end
    self
  end
end
r = Tree.new(1).leaf
r.kids << Tree.new(2).leaf
r.kids << Tree.new(3).leaf
out = []
r.walk { |x| out << x }
p out, r.kids.map { |k| k.n }

# a definer's block
class Blocks
  def go
    def self.sup(x) = x
    define_singleton_method(:nx) { |x| next 5 if x; 6 }
    self
  end
  private def hid = 7
  def pub
    def self.uses = hid
    self
  end
end
a = Blocks.new.go
p a.sup(1), a.nx(true), a.nx(false), a.pub.uses
class Poly
  def go(v)
    @v = v
    define_singleton_method(:get) { |d = nil| next d if @v.nil?; @v }
    self
  end
end
p Poly.new.go(1).get, Poly.new.go("s").get, Poly.new.go(nil).get(3), Poly.new.go(nil).get
class Loops
  def go
    define_singleton_method(:scan) do |n|
      i = 0
      while i < n
        i += 1
        next if i.odd?
        break if i > 4
      end
      return i if n > 3
      :few
    end
    self
  end
end
l = Loops.new.go
p l.scan(9), l.scan(2)
class Cfg
  attr_reader :n
  def initialize = @n = 0
  def value
    @n += 1
    v = @v = "v#{@n}"
    def self.value = @v
    v
  end
end
c = Cfg.new
p c.value, c.value, c.value, c.n, Cfg.new.value
d = Cfg.new
p d.value.size, d.value

# its keywords, and a name that builtins have
class Keywords
  def go
    o = Object.new
    def o.size = 9
    define_singleton_method(:each_pair) do |a, b = 2, *r, k: 1, **o2, &bl|
      t = [a, b, r]
      [t, k, o2, bl && bl.call(a)]
    end
    [o.size, each_pair(1), each_pair(1, 3, 4, k: 5, z: 6) { |x| x + 1 }]
  end
end
p Keywords.new.go
class KeywordsToo
  def go
    def self.pairs(a, size: 1) = [a, size]
    self
  end
  def pairs(a, size: 7) = [:cls, a, size]
end
p KeywordsToo.new.pairs(1, size: 2), KeywordsToo.new.pairs(1), KeywordsToo.new.go.pairs(1, size: 5), KeywordsToo.new.go.pairs(1)

# over an attribute of the class, and with every kind of parameter
class Over
  attr_reader :v
  def initialize = @v = 1
  def go
    def self.v = [:own, @v]
    def self.m(a, b = 2, *c, d:, **e) = [a, b, c, d, e]
    self
  end
  def m(a, b = 2, *c, d:, **e) = [:cls, a, b, c, d, e]
end
p Over.new.v, Over.new.go.v, Over.new.m(1, d: 4), Over.new.m(1, 3, 5, d: 4, f: 6)
p Over.new.go.m(1, d: 4), Over.new.go.m(1, 3, 5, d: 4, f: 6)

# a define_singleton_method of a class's own, which others do not have
class ByAlias
  def mine(name, &b) = [name, b.call]
  alias define_singleton_method mine
  def run = define_singleton_method(:foo) { 7 }
end
module Unused
  define_method(:define_singleton_method) { |n, &b| 1 }
end
class Install
  def install = define_singleton_method(:foo) { 8 }
end
p ByAlias.new.run
q = Install.new
p q.install
p q.foo
module Definer
  def define_singleton_method(n, &b) = [:mod, n, b.call]
end
class Mixed
  include Definer
  def go = define_singleton_method(:foo) { 1 }
end
class Unmixed
  def go = define_singleton_method(:foo) { 2 }
end
p Mixed.new.go
u = Unmixed.new
u.go
p u.foo
