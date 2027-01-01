# spinel: share
# An answer of a <=> that is an object is asked its own > and < with 0, as
# CRuby's rb_cmpint asks it, though the program calls neither on one.
class Gap
  attr_accessor :by
  def initialize(by) = @by = by
  def >(o) = @by > o
  def <(o) = @by < o
end

gap = Gap.new(1)
gap.by = 3
p gap.by

class Value
  attr_reader :n
  def initialize(n) = @n = n
end

def all(a, b) = [a == b, a != b, a === b]

class Spaced < Value
  include Comparable
  def <=>(o) = Gap.new(@n - o.n)
end

# an Integer below 6, an object from there
class Uneven < Value
  include Comparable
  def <=>(o) = @n > 5 ? Gap.new(@n - o.n) : @n - o.n
end

# its <=> asks == itself, so the compare runs guarded
class Guarded < Value
  include Comparable
  def <=>(o) = o == :none ? nil : Gap.new(@n - o.n)
end

# never zero
class Apart
  include Comparable
  def <=>(o) = Gap.new(1)
end

# an answer without a >
class Bare
  include Comparable
  def <=>(o) = Object.new
end

p Spaced.new(1) == Spaced.new(1), Spaced.new(1) != Spaced.new(1), Spaced.new(1) == Spaced.new(2)
p all(Uneven.new(1), Uneven.new(1)), all(Uneven.new(1), Uneven.new(2))
p all(Uneven.new(7), Uneven.new(7)), all(Uneven.new(7), Uneven.new(8)), all(Value.new(1), 3)
p Apart.new == Apart.new, Apart.new != Apart.new

boxed = [Uneven.new(7), Apart.new, 5]
p boxed[0] == Uneven.new(7), boxed[0] == Uneven.new(8), boxed.include?(Uneven.new(7)), boxed[1] == Apart.new, boxed[1] == boxed[2]

p all(Guarded.new(1), Guarded.new(1)), all(Guarded.new(1), Guarded.new(2)), all(Guarded.new(1), :none)
begin
  Bare.new == Bare.new
rescue NoMethodError => e
  puts e.message
end

# a sort, a min and between? read it the same way
p [Guarded.new(2), Guarded.new(1)].sort.map(&:n), [Spaced.new(8), Spaced.new(7)].min.n
p Uneven.new(8).between?(Uneven.new(7), Uneven.new(9)), Uneven.new(8).between?(Uneven.new(9), Uneven.new(9))
