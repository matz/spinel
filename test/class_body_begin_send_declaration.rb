# A declaration sent by a literal name (`send(:define_method, ...)`,
# `send(:attr_accessor, ...)`) in a plain `begin ... end` of a class body
# declares on the class, as one written in the body does; so does one a
# mixin hook sends to its includer from `begin include M end`.
module S
  def self.included(base)
    base.send(:define_method, :twice) { 6 }
  end
end
class A
  begin include S end
end
p A.new.twice

class B
  begin
    send(:attr_accessor, :v)
    self.send(:define_method, :w) { 7 }
  end
end
b = B.new
b.v = 3
p b.v, b.w
