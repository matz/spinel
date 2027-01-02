# A record class written by path under a module that `module D; end unless defined? D` may have opened again: the class
# body that follows reopens that record, whose own methods it makes private
module D; end unless defined? D
module D
end
module D; end unless defined? D
module D::L
  def self.x(a) = nil
end
D::L::B = Data.define(:a)
class D::L::B
  private :with
  def chg(v) = with(a: v)
end
b = D::L::B.new(a: 1)
p b, b.chg(4)
begin; b.with(a: 2); rescue NoMethodError => e; puts e.message; end
D::L::S = Struct.new(:a)
class D::L::S
  private :to_h
  def hh = to_h
end
s = D::L::S.new(3)
p s, s.hh
begin; s.to_h; rescue NoMethodError => e; puts e.message; end

if ARGV.size > 5
  module Q; end
end
module Q; V = 1; end
module Q; end unless defined? Q
class Q::K; def a = Q::V; end
p Q::K.new.a
Q::R = Struct.new(:x)
class Q::R; def twice = x * 2; end
p Q::R.new(4).twice
