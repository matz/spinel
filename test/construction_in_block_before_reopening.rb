# A block whose run time only its call knows may run before a class is reopened: an instance made there runs the
# initialize its class has at that time. It never runs before the statement that makes it.

class K
  def initialize(a) = @a = "one #{a}"
  attr_reader :a
end
class Er < StandardError
  def initialize(m = "d") = super("one #{m}")
end
class Sub < Er; end

class Bag
  def initialize(x) = @x = x
  def each = yield(@x)
end
class Keep
  def initialize(&b) = @b = b
  def call = (@b.call rescue $!.message)
end

$r = []
def build(l) = l.each { |v| $r << K.new(v).a }
def fail_in(l, k) = (l.each { |v| raise k, "x#{v}" } rescue $r << $!.message)
kept = Keep.new { K.new(5).a }
kept_raise = Keep.new { raise Sub, "q" }

[Bag.new(1), [2]].each { |b| b.each { |v| $r << K.new(v).a } }
[Bag.new(3), [4]].each { |b| (b.each { |v| raise Er, "t#{v}" } rescue $r << $!.message) }
build(Bag.new(1)); build([2])
fail_in(Bag.new(1), Er); fail_in([2], Sub)
$r << kept.call << kept_raise.call
puts $r
$r.clear

class K
  def initialize(a, b = 7) = @a = "two #{a} #{b}"
end
class Er
  def initialize(m = "d") = super("two #{m}")
end

[Bag.new(1), [2]].each { |b| b.each { |v| $r << K.new(v).a } }
[Bag.new(3), [4]].each { |b| (b.each { |v| raise Er, "t#{v}" } rescue $r << $!.message) }
build(Bag.new(1)); build([2])
fail_in(Bag.new(1), Er); fail_in([2], Sub)
$r << kept.call << kept_raise.call
puts $r

# ...also where no method constructs the class or raises it
class Only
  def initialize(a) = @a = "one #{a}"
  attr_reader :a
end
class Lone < StandardError
  def initialize(m) = super("one #{m}")
end
[Bag.new(1), [2]].each { |b| b.each { |v| puts Only.new(v).a } }
[Bag.new(3), [4]].each { |b| (b.each { |v| raise Lone, "t#{v}" } rescue puts $!.message) }
class Only
  def initialize(a) = @a = "two #{a}"
end
class Lone
  def initialize(m) = super("two #{m}")
end
[Bag.new(1), [2]].each { |b| b.each { |v| puts Only.new(v).a } }
[Bag.new(3), [4]].each { |b| (b.each { |v| raise Lone, "t#{v}" } rescue puts $!.message) }

# ...and where one receiver yields at once and another keeps the block for later
class Late
  def each(&b) = @b = b
  def go = @b.call(9)
end
class Mixed
  def initialize(a) = @a = "one #{a}"
  attr_reader :a
end
class Bad < StandardError
  def initialize(m) = super("one #{m}")
end
class Bare
  attr_reader :a
end
three = [Late.new, Late.new, Late.new]
[three[0], [1]].each { |x| x.each { |v| puts Mixed.new(v).a } }
[three[1], [2]].each { |x| (x.each { |v| raise Bad, "k#{v}" } rescue puts $!.message) }
[three[2], [3]].each { |x| x.each { |v| p Bare.new.a } }
class Mixed
  def initialize(a) = @a = "two #{a}"
end
class Bad
  def initialize(m) = super("two #{m}")
end
class Bare
  def initialize = @a = "later"
end
three.each { |x| (x.go rescue puts $!.message) }
