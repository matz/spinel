# spinel: share
# A <=> that answers an Array or an object, in a program with a > for every
# object, a top-level def. An answer with no nearer > than that one is not
# equal, as that > says; an object's own > still decides.
def >(o) = true

class Plain
end

class Gap
  def initialize(by) = @by = by
  def >(o) = @by > o
  def <(o) = @by < o
end

class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

# an Integer below 6, an Array from there
class ByArray < Value
  include Comparable
  def <=>(o) = @n > 5 ? [@n - o.n] : @n - o.n
end

class ByPlain < Value
  include Comparable
  def <=>(o) = Plain.new
end

class ByGap < Value
  include Comparable
  def <=>(o) = Gap.new(@n - o.n)
end

# its <=> asks == itself, so the compare runs guarded
class Guarded < Value
  include Comparable
  def <=>(o) = o == :none ? nil : @n > 5 ? Plain.new : Gap.new(@n - o.n)
end

p ByArray.new(7) == ByArray.new(7), all(ByArray.new(7), ByArray.new(7)), all(ByArray.new(1), ByArray.new(1))
p ByPlain.new(1) == ByPlain.new(1), all(ByPlain.new(1), ByPlain.new(1))
p ByGap.new(1) == ByGap.new(1), all(ByGap.new(1), ByGap.new(1)), all(ByGap.new(1), ByGap.new(2))
p Guarded.new(7) == Guarded.new(7), all(Guarded.new(7), Guarded.new(7)), all(Guarded.new(1), Guarded.new(1)), all(Guarded.new(1), Guarded.new(2))

boxed = [ByArray.new(7), ByPlain.new(1), ByGap.new(1), 5]
p boxed[0] == ByArray.new(7), boxed[1] == ByPlain.new(1), boxed[2] == ByGap.new(1), boxed.include?(ByGap.new(1))
