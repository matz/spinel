# `&box.h` with box boxed (it may be nil) and h an attribute holding a
# Symbol converts the Symbol as `&:succ` does; a Proc held there passes on
class Box
  attr_accessor :h
end
def keep(&b) = b
box = [Box.new, nil][0]
box.h = :succ
f = keep(&box.h)
p f.call(1)
other = [Box.new, 0][0]
other.h = proc { |x| x * 10 }
p keep(&other.h).call(2)
p [1, 2].map(&box.h)
none = [nil, Box.new][0]
begin
  keep(&none.h)
rescue NoMethodError => e
  p e.class
end
