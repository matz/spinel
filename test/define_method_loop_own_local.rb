# A define_method loop whose block writes a local of its own: each run of the
# block has its own, which the methods it defines capture.

class Names
  [:x, :y].each do |m|
    n = "s_#{m}"
    define_method(n) { n }
    define_method("#{n}=") { |v| ["#{n}=", v] }
    define_method("#{n}?") { n.frozen? }
    define_method("#{n}_add") { n << "!" }
  end
end
a = Names.new
p a.s_x, a.s_y, a.send(:s_x=, 1), a.s_x?, a.s_x.equal?(Names.new.s_x)
a.s_x_add
p a.s_x, a.s_y, Names.instance_methods(false).sort

class Kept
  H = { a: 1, b: "z" }.freeze
  H.each do |k, v|
    n = "get_#{k}"
    w = [v, v]
    define_method(n) { w << v; w }
  end
end
a = Kept.new
a.get_a
p a.get_a, a.get_b

class Inner
  [:x, :y].each do |m|
    n = "a_#{m}"
    o = "#{n}_b"
    define_method(o) { |n = 5| n }
    define_method("#{o}2") { [n, o].map { |n| n.upcase } }
    define_method("#{o}3") { x = n; [1].each { x += o }; x }
  end
end
p Inner.new.a_x_b, Inner.new.a_y_b(1), Inner.new.a_x_b2, Inner.new.a_y_b3

class Bare
  [:x, :y].each do |m|
    n = m
    define_method(n) { n }
    c = 0
    define_method("#{m}_c") { c }
  end
end
p Bare.new.x, Bare.new.y, Bare.new.y_c

class Twice
  %w[c d].each do |y|
    q = "k_#{y}"
    define_method(q) { q }
  end
  %w[c d].each do |y|
    q = "j_#{y}"
    define_method(q) { q }
  end
  q = 7
  define_method(:q) { q }
end
class TwiceSub < Twice
  %w[c d].each do |y|
    q = "k_#{y}"
    define_method(q) { super() + "TwiceSub" }
  end
end
p Twice.new.k_c, Twice.new.j_d, Twice.new.q, TwiceSub.new.k_d, TwiceSub.new.j_c

class Lists
  [:x, :y].each do |m|
    n = "s_#{m}"
    list = []
    define_method(n) { |v| list << [n, v]; list }
    define_method("#{n}_size") { list.size }
  end
end
200.times { |i| Lists.new.s_x("v#{i}"); "g" * i }
p Lists.new.s_x_size, Lists.new.s_y_size, Lists.new.s_x(1).first, Lists.new.s_y(2)

class Jumps
  [:x, :y].each do |m|
    n = "s_#{m}"
    define_method(n) { __method__ }
    define_method("#{n}_r") { return n if true; 1 }
    define_method("#{n}_l") { lambda { n }.call + n }
  end
end
p Jumps.new.s_x, Jumps.new.s_y_r, Jumps.new.s_x_l, Jumps.instance_method(:s_x).name
