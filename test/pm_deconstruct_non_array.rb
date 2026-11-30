# An array pattern on an object whose deconstruct answers nil, a Hash, an
# Integer, or an Array or nil: CRuby's TypeError for anything but an Array.
class C
  def deconstruct = nil
end
begin
  case C.new
  in [] then p :match
  end
rescue TypeError => e
  p e.message
end
class H
  def deconstruct = {a: 1}
end
begin
  case H.new
  in [x] then p x
  end
rescue TypeError => e
  p e.message
end
class I
  def deconstruct = 5
end
begin
  case I.new
  in [x] then p x
  in _ then p :other
  end
rescue TypeError => e
  p e.message
end
class Ok
  def deconstruct = [1, 2]
end
case Ok.new
in [a, b] then p [a, b]
end
class Row
  def initialize(cells) = @cells = cells
  def deconstruct = @cells
end
row = Row.new([1, 2])
Row.new(nil)
case row
in [a, b] then p [a, b]
end
