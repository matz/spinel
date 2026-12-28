# A call with a block reaches a subclass's override of a method of Object's.
class Object
  def twice(&b)
    yield 1; yield 2
  end
  def kept(&b)
    b.call(4)
  end
  def counted(k: 3, &b) = b.call(k)
end
class Shape
  def initialize = @log = []
  def draw
    sum = 0
    r = twice { |x| sum += x; next sum * 10 }
    [sum, r]
  end
  def stop = twice { |x| break [:stop, x] }
  def leave
    twice { |x| return [:leave, x] }
    :never
  end
  def pass(&blk) = self.twice(&blk)
  def pick(flag, &blk) = flag ? twice(&blk) : 0
  def nested = [1, 2].map { |n| kept { |x| x * n } }
  def keyed = counted { |x| x + 1 }
  def other(o) = o.twice { |x| @log << x }
  def of(o)
    o = Shape.new if o.nil?
    n = 0
    o.kept { |x| n += x }
    n
  end
  def log = @log
end
class Square < Shape
  def twice(&b)
    [yield(7), :square]
  end
  def kept(&b) = b.call(5)
  def counted(k: 8, &b) = b.call(k) * 100
end
class Loud < Shape
  def twice(&b)
    super
    yield 30
  end
  def kept = 11
end
[Shape, Square, Loud].each do |k|
  s = k.new
  p k, s.draw, s.stop, s.leave, s.pass { |x| x + 0.5 }, s.pick(true) { |x| x.to_s }, s.pick(false) { 1 }
  p s.nested, s.keyed, s.of(nil), s.of(k.new)
  s.other(s)
  p s.log
end

# an override that is removed again, and one that is undefined again
class Object
  def taken = yield(5)
end
class Taken
  def go = taken { |x| [x] }
  def sum
    s = 0
    taken { |x| s += x }
    s
  end
end
class TakenRemoved < Taken
  def taken = yield(1)
  remove_method :taken
end
[Taken, TakenRemoved].each { |k| p k.new.go, k.new.sum }

class Object
  def lost = yield(5)
end
class Lost
  def go = lost { |x| [x] }
end
class LostKept < Lost
  def lost = yield(2)
end
class LostUndef < LostKept
  def lost = yield(1)
  undef lost
end
class LostUndefSub < LostUndef; end
[Lost, LostKept, LostUndef, LostUndefSub].each do |k|
  p k.new.go
rescue NoMethodError => e
  puts e.message
end

# overrides that are defined after the only call
class LateShape
  def go = walk_late { |x| [x] }
end
class Object
  def walk_late(*)
    yield 1
    yield 2
  end
end
class LateSquare < LateShape; end
class LateRound < LateShape; end
p LateSquare.new.go, LateRound.new.go
class LateSquare
  def walk_late(*) = yield(11)
end
LateRound.class_eval { def walk_late(*) = yield(12) }

# an alias overrides from where it stands, and a module's method from its include
module Doubling
  def spread(*) = yield(22)
end
class Object
  def spread(*)
    yield 1
    yield 2
  end
end
class Sheet
  def go
    seen = []
    spread { |x| seen << x }
    seen
  end
end
class EarlyAlias < Sheet
  def other(*) = yield(11)
  alias spread other
end
class LateSheet
  def go
    seen = []
    spread { |x| seen << x }
    seen
  end
end
class LateAlias < LateSheet
  def other(*) = yield(11)
end
class LateInclude < LateSheet
  p new.go
  include Doubling
end
p EarlyAlias.new.go, LateAlias.new.go
class LateAlias
  alias spread other
end

# Kernel methods reopened on Object and overridden by a subclass
class Object
  def tap = [:object, yield(1)]
  def then = [:object_then, yield(2)]
end
class TapPage
  def go = tap { |x| x + 4 }
  def go_then = self.then { |x| x + 4 }
  def go_stmt
    seen = []
    tap { |x| seen << x }
    seen
  end
  def go_break = tap { |x| break [:broke, x] }
end
class TapHome < TapPage
  def tap = [:own, yield(9)]
  def then = [:own_then, yield(8)]
end
def tap_on(o) = o.tap { |x| x + 10 }
[TapPage.new, TapHome.new].each do |o|
  p o.go, o.go_then, o.go_stmt, o.go_break, tap_on(o)
end
tp = TapPage.new
p tp.tap { |x| x + 10 }

# a class header with a computed superclass runs before a later override
class Object
  def walk_hdr = yield(1)
end
module WalkHdrNS
  class Parent; end
  class Base
    def go = walk_hdr { |x| x }
  end
  class ReopenBase
    def go = walk_hdr { |x| x }
  end
end
def walk_hdr_ns
  p [:hdr_nested, WalkHdrSub.new.go]
  WalkHdrNS
end
class WalkHdrSub < WalkHdrNS::Base
  class Nested < walk_hdr_ns::Parent; end
  def walk_hdr = yield(9)
end
def walk_hdr_reopen_ns
  p [:hdr_reopen, WalkHdrReopen.new.go]
  WalkHdrNS
end
class WalkHdrReopen < WalkHdrNS::ReopenBase; end
class WalkHdrReopen < walk_hdr_reopen_ns::ReopenBase
  def walk_hdr = yield(9)
end
class WalkHdrStaticBase
  def go = walk_hdr { |x| x }
end
class WalkHdrStatic < WalkHdrStaticBase
  attr_writer :x
  class << self
    def helper = 1
  end
  class Nested < Object; end
  def walk_hdr = yield(9)
end
p [:hdr_static, WalkHdrStatic.new.go]

# a user-defined declaration word runs before a later override or undef
class WalkWordBase
  def go = walk_hdr { |x| x }
  def self.attr_reader(*)
    p [:word_override, WalkWordSub.new.go]
  end
end
class WalkWordSub < WalkWordBase
  attr_reader :foo
  def walk_hdr = yield(9)
end
class WalkWordUndefBase
  def go = walk_hdr { |x| x }
  def self.attr_reader(*)
    p [:word_undef, WalkWordUndefSub.new.go]
  end
end
class WalkWordUndefSub < WalkWordUndefBase
  attr_reader :foo
  undef walk_hdr
end
