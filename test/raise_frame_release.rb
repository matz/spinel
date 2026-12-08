# A release build's backtrace is its raise point's frame, as CRuby's first
# line reads: file:line:in 'label'.
def first_frame
  yield
  puts "no raise"
rescue => e
  puts e.backtrace.first
end

class Shape
  def area
    raise ArgumentError, "no area"
  end

  def each_side
    [1, 2].each { |s| raise "side #{s}" if s == 2 }
  end

  def nested
    [1].each { [2].map { raise "two levels" } }
  end

  def self.build
    raise RangeError, "build"
  end

  class << self
    def make = raise("make")
  end
end

module Geo
  class Line
    def len = raise(IndexError, "len")
  end
end

def Shape.parse(s) = raise(TypeError, s)

Pair = Struct.new(:a, :b) do
  def sum = raise("no sum")
end


first_frame { Shape.new.area }
first_frame { Shape.new.each_side }
first_frame { Shape.new.nested }
first_frame { Shape.build }
first_frame { Shape.make }
first_frame { Geo::Line.new.len }
first_frame { Shape.parse("x") }
first_frame { Pair.new(1, 2).sum }
first_frame { raise "in a block of the top level" }

# a re-raise keeps the frame of the first raise
first_frame do
  begin
    Shape.new.area
  rescue => e
    raise e
  end
end
first_frame do
  begin
    Shape.new.area
  rescue
    raise
  end
end
# a new raise in a rescue has its own, and its cause keeps the first
begin
  begin
    Shape.new.area
  rescue
    raise IOError, "again"
  end
rescue => e
  puts e.backtrace.first
  puts e.cause.backtrace.first
end

# full_message starts with the frame, and a never raised exception has none
begin
  raise ArgumentError, "fm"
rescue => e
  puts e.full_message(highlight: false).lines.first
end
p ArgumentError.new("never").backtrace
