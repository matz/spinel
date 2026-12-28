# `m::X = v` with m a value gives the constant to the class or module m is,
# and to no other.
class A; end
class B; end
class C; X = 1; end
module Out
  class A; class Type; end; end
  class B; class Type; end; end
end
def pick(m) = m

m = B
m::X = 3
p B::X, defined?(A::X), C::X

pick(A)::NAME = "a"
p A::NAME, defined?(B::NAME)

# each its own
[A, B].each_with_index { |k, i| k::POS = i }
p A::POS, B::POS, defined?(C::POS)

# a nested class of the value
o = Out::B
o::Type::SIZE = 7
p Out::B::Type::SIZE, defined?(Out::A::Type::SIZE)

# the value of the write, and the order of its parts
def say(s, v)
  puts s
  v
end
p((say("recv", A)::LATE = say("value", [1, 2])))
p A::LATE

# a class it names
m = C
m::Made = Class.new { def hi = :hi }
p C::Made, C::Made.new.hi

# read through self and through a subclass
class Base; def self.kind = self::KIND; end
class One < Base; end
class Two < Base; end
[One, Two].each { |k| k::KIND = k.name.downcase }
p One.kind, Two.kind
class Kid < One; end
p Kid.kind, Kid::KIND
begin
  Base.kind
rescue NameError => e
  puts e.message
end

# a multiple assignment
m = A
m::L, n, (m::M, q) = 1, 2, [3, 4]
p A::L, n, A::M, q, defined?(B::L)

# Object's are the top level's
m = Object
m::TOP = :top
p TOP, Object::TOP

m = 5
begin
  m::X = 1
rescue TypeError => e
  puts e.message
end

# an unnamed class has its own
anon = Class.new
anon::Held = 5
p anon::Held

# a multiple assignment whose value is used, a rescue's variable, a loop's
m2 = A
r = (m2::U, w = 8, 9)
p r, A::U, w
[A, B].each do |k|
  raise k.name.downcase
rescue => k::ERR
  p k::ERR.message
end
p A::ERR.message, B::ERR.message
k = B
for k::STEP in [5] do p k::STEP end
p B::STEP, defined?(A::STEP)

# a name that is a class of other modules
none = Out
none::Type = 5
p Out::Type, Out::A::Type, Out::B::Type
begin
  o = Out::A
  o::Type = 6 if ARGV.size > 0
rescue NotImplementedError
  p :over
end

# a class or module the program does not write, each its own
[String, Array].each { |k| k::TAG = k.name }
p [String, Array, Hash].map { |k| defined?(k::TAG) && k::TAG }
m = Comparable
m::TAG = "c"
p m::TAG
m = A
m::TAG = "a"
p A::TAG, [String, A].map { |k| k::TAG }

# unnamed ones
one = Class.new
two = Module.new
[one, two].each_with_index { |k, i| k::NUM = i }
p one::NUM, two::NUM
one::NUM2 = nil
p one::NUM2
one::LIST = [1]
one::LIST << 2
p one::LIST
begin
  p two::LIST
rescue NameError
  p :none
end

# a class made by the write goes to the class the value is, in a program of many classes
class C01; end; class C02; end; class C03; end; class C04; end; class C05; end
class C06; end; class C07; end; class C08; end; class C09; end; class C10; end
class C11; end; class C12; end; class C13; end; class C14; end; class C15; end
[C03, C12].each { |k| k::Item = Class.new }
p C03::Item, C12::Item, C03::Item.equal?(C12::Item), defined?(C04::Item)
m = C07
r = (m::Rec = Struct.new(:a))
p r, C07::Rec.new(1)
