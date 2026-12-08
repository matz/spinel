# `when pat` with pat typed as a base class and holding an object of a
# subclass runs that subclass's #=== (its own, or Kernel#=== reaching its
# own #==), as `pat === x` does: the arm called the base class's method for
# every object it held.
class Plain
  def ==(o) = o == 1 || o == "s" || o == :s
end

class AddsEqq < Plain
  def ===(o) = false
end

class OwnEq < Plain
  def ==(o) = o == 2
end

class Inherits < Plain
end

class Pos
  def ===(o) = o > 0
end

class Big < Pos
  def ===(o) = o > 5
end

#: (Integer) -> Plain
def make(i)
  case i
  when 0 then Plain.new
  when 1 then AddsEqq.new
  when 2 then OwnEq.new
  else Inherits.new
  end
end

#: (bool) -> Pos
def make_pos(big) = big ? Big.new : Pos.new

#: (bool) -> Plain?
def maybe(none) = none ? nil : AddsEqq.new

class Holder
  def initialize(pat) = (@pat = pat)

  def test(x)
    case x
    when @pat then :hit
    else :miss
    end
  end
end

4.times do |i|
  pat = make(i)
  row = [1, 2, "s", :s, 1.5, nil].map do |subj|
    case subj
    when pat then 1
    else 0
    end
  end
  row << (case 1 when make(i) then 1 else 0 end)
  row << Holder.new(pat).test(1) << Holder.new(pat).test(2)
  v = case 2
      when pat then :pat
      when Plain then :plain
      end
  row << v
  p row
end

[false, true].each do |big|
  q = make_pos(big)
  p([3, 7].map { |n| case n when q then :y else :n end })
end

[true, false].each do |none|
  m = maybe(none)
  p([1, nil].map { |n| case n when m then :y else :n end })
end

# a family #=== the arm cannot pass the subject to (a String parameter for
# an Integer subject) keeps the typed arm, which compiles as before
class Len
  def ===(o) = o > 0
end

class Wide < Len
  def ===(o) = o.size > 1
end

#: () -> Len
def make_len = Len.new
p(Wide.new === "xy")
w = make_len
p([3, -1].map { |n| case n when w then :y else :n end })

# the statement form of case: its value unused
def tally(pat)
  r = []
  [1, 2].each do |subj|
    case subj
    when pat then r << :hit
    else r << :miss
    end
    r << subj
  end
  r
end

4.times { |i| p tally(make(i)) }

# a family #=== whose String parameter is the shared handle takes a String
# subject as one
class Word
  def ==(o) = false
end

class Long < Word
  def ===(o) = o.size > 1
end

def grow(x) = Long.new === (x << "z")

#: (bool) -> Word
def make_word(long) = long ? Long.new : Word.new

p grow(+"a")
[false, true].each do |long|
  wd = make_word(long)
  p(["ab", "c"].map { |s| case s when wd then :y else :n end })
end

# a family #== whose parameter takes another type than the subject's: the
# arm stays typed, as before
class Above
  def ==(o) = o > 0
end

class Sized < Above
  def ==(o) = o.size > 1
end

#: (bool) -> Above
def make_above(sized) = sized ? Sized.new : Above.new

p Sized.new == "ab"
[false, true].each do |sized|
  a = make_above(sized)
  p([3, 5].map { |n| case n when a then :y else :n end })
end

# a family #== with an optional or a rest parameter takes the subject as a
# call does
class Bound
  def ==(o) = false
end

class OptBound < Bound
  def ==(o, k = 2) = o > k
end

class RestBound < Bound
  def ==(*os) = os[0] > 1
end

#: (Integer) -> Bound
def make_bound(i) = i == 0 ? Bound.new : i == 1 ? OptBound.new : RestBound.new

3.times do |i|
  bd = make_bound(i)
  p([1, 3].map { |n| case n when bd then :y else :n end })
end

# a family #== whose object parameter's class has a built class below it:
# the arm stays typed, as before
class Pt
  attr_reader :v

  def initialize(v) = (@v = v)
end

class SubPt < Pt
end

class Near
  def ==(o) = o.v > 2
end

class Far < Near
  def ==(o) = o.v > 4
end

#: (bool) -> Near
def make_near(far) = far ? Far.new : Near.new

#: (Integer) -> Pt
def make_pt(i) = i > 4 ? SubPt.new(i) : Pt.new(i)

p(Near.new == Pt.new(3), Far.new == Pt.new(3))
[false, true].each do |far|
  nr = make_near(far)
  row = [1, 3, 5, 6].map { |i| x = make_pt(i); case x when nr then :y else :n end }
  p row unless far
end

# a subject that may be nil, where a family #== takes an object: the hook's
# guard takes no nil, and the arm stays typed, as before
class Opt
  def ==(o) = o.nil? || o.v > 2
end

class StrictOpt < Opt
  def ==(o) = !o.nil? && o.v > 4
end

#: (bool) -> Opt
def make_opt(strict) = strict ? StrictOpt.new : Opt.new

#: (Integer) -> Pt?
def maybe_pt(i) = i == 0 ? nil : Pt.new(i)

p(Opt.new == Pt.new(3), StrictOpt.new == Pt.new(3))
[false, true].each do |strict|
  op = make_opt(strict)
  row = [0, 3, 5].map { |i| x = maybe_pt(i); case x when op then :y else :n end }
  p row unless strict
end

# a subclass #=== whose parameter holds its nil beside the number takes
# the subject in that form
class Gauge
  def ===(o) = o == 1
end

class HighGauge < Gauge
  # @rbs (Integer?) -> bool
  def ===(o) = !o.nil? && o > 5
end

class Scale
  def ===(o) = o == 1.5
end

class HighScale < Scale
  # @rbs (Float?) -> bool
  def ===(o) = !o.nil? && o > 5.0
end

# @rbs (Gauge, Integer) -> Symbol
def gauge(pat, x)
  case x
  when pat then :y
  else :n
  end
end

# @rbs (Scale, Float) -> Symbol
def scale(pat, x)
  r = case x
      when pat then :y
      else :n
      end
  r
end
p gauge(Gauge.new, 1), gauge(HighGauge.new, 7), gauge(HighGauge.new, 2)
p scale(Scale.new, 1.5), scale(HighScale.new, 7.5), scale(HighScale.new, 2.0)

# a fresh subject stays rooted across a subclass #=== that lets go of its
# parameter and collects: the next `when` reads it
class Keep
  def ===(o) = false
end

class Drop < Keep
  def ===(o)
    o = nil
    a = []
    2000.times { |i| a << ("z" * 64) + i.to_s }
    GC.start
    false
  end
end

# @rbs (Keep, Integer) -> Symbol
def keep(pat, n)
  case "ab" + n.to_s
  when pat then :pat
  when "ab1" then :ab1
  else :other
  end
end

# @rbs (Keep, Integer) -> Symbol
def keep_value(pat, n)
  r = case "ab" + n.to_s
      when pat then :pat
      when "ab1" then :ab1
      else :other
      end
  r
end
ks = []
6.times { |i| ks << keep(Drop.new, i % 3) << keep_value(Drop.new, i % 3) << keep(Keep.new, 1) }
p ks.tally
