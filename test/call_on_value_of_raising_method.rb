# A call on the value of a method that only raises, and an attribute `||=` or
# `&&=` on a value nothing gives the reader: the exception is raised at run
# time, not refused at compile time.
class Shape
  def area(x = nil) = raise(NotImplementedError, "abstract")
end
class Square
  def area(x = nil) = x
end
l = [Shape.new, "s"]
begin
  p l[0].area.length
rescue NotImplementedError => e
  puts e.message
end
p Square.new.area

# ...and as an operand, an argument, or one of several values
def try
  p yield
rescue NotImplementedError => e
  puts e.message
end
i = 3
try { 1 + l[0].area }
try { l[0].area * 2 }
try { i > l[0].area }
try { -l[0].area }
try { "s" == l[0].area }
try { "#{l[0].area.length} #{l[0].area}" }
try { x, y = 1, l[0].area; [x, y] }
try { l[0].area[0] += 1 }
try { l[0].area[0] ||= 1 }
try { [1, 2].inject(0) { |m, q| m + l[0].area } }
try { case i when l[0].area then 1 end }

# a method that ends in a throw, and a name another class answers with a reader
class Jump
  def leave = throw(:out, 5)
  def width = raise(NotImplementedError, "no width")
end
class Box
  def leave = 1
  attr_reader :width
  def initialize = @width = 2
end
j = [Jump.new, "s"]
p Box.new.leave, Box.new.width
p(catch(:out) { 1 + j[0].leave })
p(catch(:out) { "#{-j[0].leave}" })
try { 1 + j[0].width }
try { x, y = 1, j[0].width; [x, y] }

h = {}
begin
  h.label ||= 5
rescue NoMethodError => e
  puts e.name
end
begin
  h.label &&= 5
rescue NoMethodError => e
  puts e.name
end
