class Box
  def initialize; @s = +"abc"; end
  def s = @s
end
class U
  def s(v = $h) = v
end
$h = +"h"
[Box.new, U.new].each { |b| y = b.s; y << "?"; p b.s }
p $h
