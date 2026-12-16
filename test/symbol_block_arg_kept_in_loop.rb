# A proc made from a Symbol an untraced reader returns (an attr_accessor
# writes the ivar), kept from each pass of a loop: each proc calls the
# Symbol read where it was made.
class Box
  attr_accessor :h
  def value = @h
end
def keep(&b) = b

box = Box.new
saved = []
i = 0
while i < 2
  box.h = i == 0 ? :succ : :pred
  saved << keep(&box.value)
  i += 1
end
p saved.map { |f| f.call(1) }
