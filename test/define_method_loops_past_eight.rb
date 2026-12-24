# A class body with more loops over define_method than the eight rounds that
# unrolled one loop of a body each.
class C
  [:a0, :b0].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a1, :b1].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a2, :b2].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a3, :b3].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a4, :b4].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a5, :b5].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a6, :b6].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a7, :b7].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a8, :b8].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a9, :b9].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a10, :b10].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
  [:a11, :b11].each do |n|
    m = "#{n}_x"
    define_method(m) { m }
  end
end
c = C.new
p c.a0_x, c.b8_x, c.a11_x
p C.instance_methods(false).size

# A constant's table unrolls in the same round as the loops before it, and a
# loop whose bodies read a constant in the next.
class D
  T = [:t0, :t1].freeze
  U = [:u0, :u1]
  [:d0].each { |n| define_method(n) { n } }
  T.each { |n| define_method(n) { n } }
  U.each { |n| define_method(n) { U.size } }
  U.each { |n| define_method(:"#{n}_x") { n } }
  T.each { |n| define_method(:"#{n}_y") { n } }
  [:d1].each { |n| define_method(n) { T } }
end
d = D.new
p d.d0, d.t1, d.u0, d.u1_x, d.t0_y, d.d1
