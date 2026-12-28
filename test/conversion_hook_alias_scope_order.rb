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

# a right target after a rest takes the last element, and a left target before a rest takes the first
class Own8; end
R8 = Range
*rest8, R8 = 0, Own8
class R8; def to_a = [:own8]; end
class Own9; end
R9 = Range
R9, *rest9 = Own9, 0
class R9; def to_a = [:own9]; end

# an include in a nested module changes that module's ancestors, not N11's: `M11::R = Own11` always rebinds
class Own11; end
module M11; R = Range; end
module N11
  module Inner; include Enumerable; end
  M11::R = Own11
end
class M11::R; def to_a = [:own11]; end

# `const_set(:R, Own12)` as a module body's last statement rebinds R where the call stands
class Own12; end
module M12; R = Range; end
module M12
  const_set(:R, Own12)
end
class M12::R; def to_a = [:own12]; end

# `S13 = R13 = Own13` runs the inner write too, and `R14 &&= Own14` writes (R14 holds a class)
class Own13; end
R13 = Range
S13 = R13 = Own13
class R13; def to_a = [:own13]; end
class Own14; end
R14 = Range
R14 &&= Own14
class R14; def to_a = [:own14]; end

# `extend` changes N15's singleton class, not the constant lookup in its body: `M15::R = Own15` rebinds
class Own15; end
module Helpers15; module M15; end; end
module M15; R = Range; end
module N15
  extend Helpers15
  M15::R = Own15
end
class M15::R; def to_a = [:own15]; end

p [*(1..3)]
p R13.new.to_a, R14.new.to_a, M15::R.new.to_a
p M11::R.new.to_a, M12::R.new.to_a
p R8.new.to_a, R9.new.to_a
p R3.new.to_a, R4.new.to_a, R7.new.to_a, M1::A.new.to_a, M2::A.new.to_a
