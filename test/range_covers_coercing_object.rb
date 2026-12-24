# A Range of numbers compares an object with its ends as CRuby does: the first
# end's <=> asks the object's #coerce, and the object's own <=> meets the last.
class Meter
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other) = [Meter.new(other), self]
  def <=>(other) = v <=> (other.is_a?(Meter) ? other.v : other)
end

class Grade
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other) = [Grade.new(other), self]
  def <=>(other) = v <=> (other.is_a?(Grade) ? other.v : other)
end

# (a <=> alone: the first end finds nothing to compare it with)
class Bare
  def initialize(v) = @v = v
  def <=>(other) = @v <=> other
end

class Declines
  def coerce(other) = nil
end

class Fails
  def coerce(other) = raise(ArgumentError, "no pair")
end

def meter(v) = Meter.new(v)

p [(1..3).include?(meter(2)), (1..3).member?(meter(3)), (1..3).cover?(meter(4)), (1..3) === meter(1)]
p [(1...3).include?(meter(3)), (1...3) === meter(2.9)]
p [(1..) === meter(2), (1..).cover?(meter(0)), (..3) === meter(2), (...3).cover?(meter(3))]
p [(1.0..3.0) === meter(2), (1.0..3.0).include?(meter(3)), (1.0...3.0).cover?(meter(3)), (1.0..).member?(meter(9))]
p [(1..3.5) === meter(3.5), (1...3.5) === meter(3.5), (1.5..3) === meter(1), (1.5..3) === meter(2)]
p [(1..3).include?(Grade.new(2)), (1..3) === Grade.new(4), (1.0..3.0).cover?(Grade.new(2))]
p [(1..3) === Bare.new(2), (..3) === Bare.new(2), (...2) === Bare.new(2)]
p [(1..3) === Declines.new, (1..3) === Object.new, (..3).cover?(Object.new)]
begin
  (1..3) === Fails.new
rescue ArgumentError => e
  p e.message
end

# a boxed object, and a boxed Range
x = [meter(2), "a"][0]
p [(1..3) === x, (1..3).include?(x), (1..3).cover?(x), (3..4) === x, (1.0..3.0) === x]
[1..3, 1.0..3.0, 5.., "a"].each do |r|
  next unless r.is_a?(Range)
  p [r === meter(2), r.include?(meter(2)), r.member?(meter(6)), r.cover?(meter(2)), r === x]
end

# where a pattern names neither method
def size(m)
  case m
  when 0...1 then :small
  when 1.0..3.0 then :middle
  when 4, 5.. then :large
  else :none
  end
end
p [size(meter(0.5)), size(meter(2)), size(meter(7)), size(meter(3.5)), size(Grade.new(1)), size("a"), size(2)]

def match(h)
  case h
  in {at: 1..3} then :near
  in {at: 4..} then :far
  else :none
  end
end
p [match({at: meter(2)}), match({at: meter(4)}), match({at: meter(0)})]

list = [meter(1), meter(2), meter(5)]
p [list.grep(2..6).map(&:v), list.any?(6..), list.all?(1..5), list.grep_v(..1).size]
