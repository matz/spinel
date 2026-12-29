# frozen_string_literal: true

p Rational(0.1, 86400)
p Rational(1e30)
p Rational(1e-20)
p Rational(1e30, 86400)
p Rational(2**70, 0.5)
p Rational(0.5, 2**70)
p Rational("10000000000000000000000/3", 2)
p Rational(1, "10000000000000000000000/3")
p Rational("100000000000000000000e-1_0", 1)
p Rational("100000000000000000000e-1_0", 1, exception: false)
p Rational("1/100000000000000000000e-1_0")

# Identity preserved for small Rational
r = Rational(3, 4)
p Rational(r).equal?(r)

# exception: false with overflow, big inputs, invalid inputs, and domain errors
p Rational(0.1, 86400, exception: false)
p Rational(1e30, exception: false)
p Rational(2**70, 3, exception: false)
p Rational("10000000000000000000000/3", exception: false)
p Rational("bad", exception: false)
p Rational("1/0", exception: false)
p Rational(1 + 0i, exception: false)
p Rational(1 + 1i, exception: false)
p Rational(nil, exception: false)
p Rational(1e30, nil, exception: false)

# User objects with #to_r and #to_int
class WithToR
  def to_r = Rational(3, 4)
end

class WithBigToR
  def to_r = Rational(2**70, 3)
end

class WithToInt
  def to_int = 7
end

class PrivateToRWithToInt
  def to_int = 9
  private
  def to_r = Rational(5, 6)
end

class PrivateToROnly
  private
  def to_r = Rational(5, 6)
end

class MissingToR
  def respond_to_missing?(m, priv = false) = m == :to_r
  def method_missing(m, *a) = m == :to_r ? Rational(7, 8) : super
end

class MissingToRWithToInt
  def to_int = 9
  def respond_to_missing?(m, priv = false) = m == :to_r
  def method_missing(m, *a) = m == :to_r ? Rational(7, 8) : super
end

class MissingToRNoRTMWithToInt
  def to_int = 9
  def method_missing(m, *a) = m == :to_r ? Rational(7, 8) : super
end

class MissingUnrelated
  def method_missing(m, *a) = super
end

p Rational(WithToR.new)
p Rational(WithToR.new, 2)
p Rational(WithBigToR.new, 2)
p Rational(WithToInt.new)
p Rational(WithToInt.new, 2)
p Rational(WithToR.new, exception: false)
p Rational(WithToInt.new, exception: false)
p Rational(Object.new, exception: false)

p Rational(PrivateToRWithToInt.new)
p Rational(PrivateToRWithToInt.new, 2)
p Rational(PrivateToRWithToInt.new, exception: false)
p Rational(PrivateToRWithToInt.new, 2, exception: false)
p Rational(PrivateToROnly.new)
p Rational(PrivateToROnly.new, 2)
p Rational(PrivateToROnly.new, exception: false)
p Rational(MissingToR.new)
p Rational(MissingToR.new, 2)
p Rational(MissingToR.new, exception: false)
p Rational(MissingToRWithToInt.new)
p Rational(MissingToRWithToInt.new, 2)
p Rational(MissingToRNoRTMWithToInt.new)
p Rational(MissingToRNoRTMWithToInt.new, 2)
p Rational(MissingUnrelated.new, exception: false)
p Rational(:bad, 0, exception: false)
p Rational(nil, Float::NAN, exception: false)
p Rational("bad", Float::NAN, exception: false)

# Two-phase operand conversion order (to_int on both operands before to_r)
class StateNum
  def to_r = Rational($rat_state, 1)
end

class StateDen
  def to_int
    $rat_state = 2
    2
  end
end

class FixedDen
  def to_int = 2
end

class BadToRStr
  def to_r = "bad"
end

class BadToRInt
  def to_r = 42
end

class BadToRNil
  def to_r = nil
end

class BadToRNoMeth
  def to_r = raise(NoMethodError, "boom")
end

class BadToIntStr
  def to_int = "bad"
end

class BadToIntNoMeth
  def to_int = raise(NoMethodError, "boom")
end

class BadToIntWithPrivToR
  def to_int
    $rat_trace << :to_int
    "bad"
  end
  private
  def to_r
    $rat_trace << :to_r
    Rational(3, 4)
  end
end

$rat_state = 1
p [:stateful_raise, Rational(StateNum.new, StateDen.new)]
$rat_state = 1
p [:stateful_soft, Rational(StateNum.new, StateDen.new, exception: false)]
$rat_state = 1
p [:fixed_raise, Rational(StateNum.new, FixedDen.new)]
$rat_state = 1
p [:fixed_soft, Rational(StateNum.new, FixedDen.new, exception: false)]

p [:priv_only_2_soft, Rational(PrivateToROnly.new, 2, exception: false)]
p [:bad_tor_str_2, Rational(BadToRStr.new, 2, exception: false)]
p [:bad_tor_int_2, Rational(BadToRInt.new, 2, exception: false)]
p [:bad_tor_nil_2, Rational(BadToRNil.new, 2, exception: false)]
p [:bad_tor_nm_2, Rational(BadToRNoMeth.new, 2, exception: false)]
p [:bad_toint_str_2, Rational(BadToIntStr.new, 2, exception: false)]
p [:bad_toint_nm_2, Rational(BadToIntNoMeth.new, 2, exception: false)]
p [:missing_obj_2, Rational(Object.new, 2, exception: false)]
p [:missing_unrel_2, Rational(MissingUnrelated.new, 2, exception: false)]
$rat_trace = []
p [:bad_toint_priv_tor, Rational(BadToIntWithPrivToR.new, 2, exception: false), $rat_trace]

[
  -> { Rational(Float::NAN) },
  -> { Rational(Float::INFINITY) },
  -> { Rational(Float::NAN, exception: false) },
  -> { Rational(:bad, Float::NAN, exception: false) },
  -> { Rational(Float::NAN, :bad, exception: false) },
  -> { Rational(Float::NAN, "bad", exception: false) },
  -> { Rational(1, 0, exception: false) },
  -> { Rational(1e30, nil) },
  -> { Rational(Float::NAN, nil) },
  -> { Rational(1e30, :sym) },
  -> { Rational(MissingUnrelated.new) },
  -> { Rational(MissingUnrelated.new, 2) },
].each do |f|
  begin
    p f.call
  rescue => e
    p [e.class, e.message]
  end
end
