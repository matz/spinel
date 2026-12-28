# A constant alias that a later write, a singleton-class write or a shadowed Object makes name no builtin: each
# class header below reopens a class of the program, so Range#to_a stays the builtin and the splat runs.
$VERBOSE = nil

# `Object::Range` inside M reads M's own Object
module M1
  class Range; end
  module Object
    class Range; end
  end
  A = Object::Range
end
class M1::A
  def to_a = [:m1]
end

# M2's own Object holds a class Range: `Object::Range` is that class
module M2
  module Object
    class Range; end
  end
  A = Object::Range
end
class M2::A
  def to_a = [:m2]
end

# `::R3 = Own3` in `class << self` writes the top level's R3
class Own3; end
R3 = Range
class << self; ::R3 = Own3; end
class R3; def to_a = [:own3]; end

# BEGIN runs first, so `R4 = Own4` hides its write
class Own4; end
R4 = Own4
BEGIN { R4 = Range }
class R4; def to_a = [:own4]; end

# a class body inside `class << self` writes the top level's R7 too
class Own7; end
R7 = Range
class << self; class X7; ::R7 = Own7; end; end
class R7; def to_a = [:own7]; end

p [*(1..3)]
p R3.new.to_a, R4.new.to_a, R7.new.to_a, M1::A.new.to_a, M2::A.new.to_a
