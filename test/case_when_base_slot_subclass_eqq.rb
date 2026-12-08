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
