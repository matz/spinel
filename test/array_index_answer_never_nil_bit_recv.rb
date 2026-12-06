# A bit operation whose receiver is never nil by its form -- an Integer
# literal, a constant set to one, an Integer operator's answer, a
# conditional of such, a local or an ivar that only ever holds such, a
# parameter an RBS signature declares Integer -- cannot meet a typed
# Array's index answer that is nil, so it leaves that answer an Integer
# that may be nil (an_int_nil_sensitive_use). json's State#__esc and
# Parser#__flag are such, and before, `require "json"` alone boxed every
# index query of the program: a method declared to return Integer that
# answers one gave way to the box, and --strict-rbs refused it.
# (array_index_answer_bitwise_method: a receiver that may be nil still
# boxes them, as CRuby's nil answers & | ^.)
module Flags
  A = 1
  B = 4
end

class Keys
  def initialize
    @keys = ["a", "b", "c"]
    @flags = Flags::A
  end

  #: (String) -> Integer
  def index(key)
    k = @keys.index(key)
    return -1 if k == nil
    k
  end

  def set(on, bit)
    @flags = on ? (@flags | bit) : (@flags & ~bit)
    @flags
  end

  def esc(ascii, slash)
    (ascii ? 1 : 0) | (slash ? 2 : 0)
  end

  def mods(names)
    m = 0
    names.each { |n| m |= Flags::B if n == "b" }
    m |= Flags::A
    m
  end

  #: (Integer, Integer) -> Integer
  def low(a, b)
    (a & 255) + (b & 255)
  end
end

k = Keys.new
p k.index("b")
p k.index("z")
p k.set(true, 2)
p k.set(false, 1)
p k.esc(true, false)
p k.esc(false, true)
p k.mods(["a", "b"])
p k.low(0x1234, 0x10ff)
p (true ? Flags::A | (false ? 0 : Flags::B) : 0) | 2
