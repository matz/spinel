# `m::X ||= v`, `m::X &&= v` and `m::X += v` where m is a value: a local, a
# call, self in a method. Each reads and writes the constant of the class m is.
module M; F = false; N = nil; T = 1; end
$n = 0
def par = ($n += 1; M)
def val(v) = (puts "val #{v}"; v)
par::T ||= val(2)
par::U ||= val(3)
par::T &&= val(4)
p M::T, M::U, $n
p(par::U ||= val(5))
p(par::F &&= val(6))
p(par::N ||= val(7))
p M::N, $n
x = (par::W ||= val("w")).upcase
p x, M::W
if (par::Q ||= false) then p 1 else p 2 end

# a class memoizes in its own constant, or finds a superclass's
class Memo
  def set(v) = (self.class::D ||= v)
end
class SubMemo < Memo; end
p Memo.new.set(3), SubMemo.new.set(4)
p Memo::D, SubMemo.const_defined?(:D, false)

module Mix
  def limit = (self.class::LIMIT ||= default)
  def default = 10
end
class P1; include Mix; end
class P2; include Mix; LIMIT = 3; end
p P1.new.limit, P2.new.limit, P1::LIMIT, P1.new.limit
[P1, P2].each { |k| k::NAME ||= k.name.downcase }
p P1::NAME, P2::NAME
pr = ->(k, v) { k::Z ||= v }
pr.(P1, [1])
pr.(P2, "z")
P1::Z << 2
p P1::Z, P2::Z

class Base
  def self.cache = (self::CACHE ||= {})
  def self.add(k, v) = cache[k] = v
  def self.count = (self::COUNT ||= 0)
  def self.bump = (self::COUNT += 1)
end
class A < Base; COUNT = 5; end
class B < Base; COUNT = 7; end
A.add(:a, 1)
B.add("b", [2])
p A.cache, B.cache, Base.constants
A.bump
2.times { B.bump }
p A.count, B.count

class Rec
  def self.row = (self::Row ||= Struct.new(:a, :b))
end
r = Rec.row.new(1, 2)
p r.a, r.b, Rec.row.equal?(Rec::Row)

# operators
m = M
m::BITS ||= 1
m::BITS <<= 3
m::BITS |= 1
p M::BITS
m::S ||= "a"
m::S += "b"
p M::S

# what is no class or module raises, and an unset constant for `&&=`
class O
  def go = (self::X ||= 1)
end
def err
  yield
rescue NameError, TypeError => e
  puts "#{e.class}: #{e.message.sub(/0x\h+/, "XX")}"
end
err { O.new.go }
err { m::NONE &&= 1 }
o = 3
err { o::C ||= 1 }

# under defined? nothing runs, and each is an assignment, the plain write too
module Seen; X = 1; end
def seen = (puts "called"; Seen)
p defined?(seen::X ||= 2), defined?((seen::X &&= 2)), defined?(seen::X += (puts "v"; 2)), defined?(seen::Y = 2)
p Seen::X, Seen.constants

# a long name is kept whole
module Long; end
l = Long
l::Naaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa ||= 5
l::Naaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa += 1
p l::Naaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, Long.constants.map(&:size)
