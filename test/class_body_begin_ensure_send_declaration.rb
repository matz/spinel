# A declaration sent by a literal name in `begin ... ensure ... end` of a
# class body declares on the class, as one in a plain `begin` does.
module S
  def self.included(base)
    base.send(:define_method, :twice) { 6 }
  end
end
class A
  begin
    include S
  ensure
    X = 1
  end
end
p A.new.twice, A::X
class B
  begin
    send(:attr_accessor, :v)
    self.send(:define_method, :w) { 7 }
  ensure
  end
end
b = B.new
b.v = 3
p b.v, b.w
