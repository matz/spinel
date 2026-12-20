# A reader the program writes out, `def wr = @wr`, returns nil where
# initialize left the instance variable unset, and a subclass can override a
# reader to return nil. A call on the reader's result, or on a local that
# holds it, runs the method the program defines in NilClass.
class Writer
  def write_piece = 1
end

class NilClass
  def write_piece = :none
end

class Hold
  def initialize(set) = (@wr = Writer.new if set)
  def wr = @wr
end

class Late
  def set = @wr = Writer.new

  def wr
    @count = (@count || 0) + 1
    @wr
  end
end

class Solid
  def initialize = @wr = Writer.new
  def wr = @wr
end

class Base
  attr_reader :wr

  def initialize = @wr = Writer.new
end

class Empty < Base
  def wr = nil
end

[true, false].each do |s|
  h = Hold.new(s)
  w = h.wr
  p w.write_piece, h.wr.write_piece
end

l = Late.new
p l.wr.write_piece
l.set
p l.wr.write_piece

s = Solid.new
w = s.wr
p w.write_piece, s.wr.write_piece

[Base.new, Empty.new].each do |h|
  w = h.wr
  p w.write_piece, h.wr.write_piece
end

class InClass
  def initialize(set) = (@wr = Writer.new if set)
  def wr = @wr
  def go = wr.write_piece

  def go_local
    x = wr
    x.write_piece
  end

  def go_self
    x = self.wr
    x.write_piece
  end
end

[false, true].each do |s|
  h = InClass.new(s)
  p h.go, h.go_local, h.go_self
  y = h.wr
  p y.write_piece
end

# a conversion the reader's class defines: nil runs NilClass's own
class Conv
  def to_s = "c"
  def to_i = 9
  def inspect = "C"
end

class ConvHold
  def initialize(set) = (@wr = Conv.new if set)
  def wr = @wr
  def go = wr.to_s
  def go_local
    x = wr
    x.to_s
  end
end

[false, true].each do |s|
  h = ConvHold.new(s)
  p h.wr.to_s, h.go, h.go_local, h.wr.to_i, h.wr.inspect, "#{h.wr}"
end
