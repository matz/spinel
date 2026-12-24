# spinel: int64
# Unary ~ on a boxed receiver when a program class defines its own ~: the
# class's method answers, and the builtin kinds keep theirs.
class Box
  def initialize(v) = @v = v
  def ~ = @v * 2
end
boxes = [Box.new(1), Box.new(2)]
boxes = (boxes.nil? ? nil : boxes)
p boxes.map(&:~)
mixed = [Box.new(5), 3, 2 ** 70]
mixed.each { |v| p(~v) }
p mixed.map(&:~)
begin
  x = [nil, Box.new(1)][0]
  ~x
rescue NoMethodError => e
  p e.class
end
