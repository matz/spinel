# `x && x.then { return .. }`: the block gives no value, the other side has a type.
class Pt; attr_reader :x; def initialize(x) = @x = x; end
def a1(a) = a && a.then { |m| return m.sum }
p a1([3, 4]), a1(nil)
def a2(h)
  r = h && h.then { |m| return m.size }
  r.nil?
end
p a2({ a: 1 }), a2(nil)
def a3(o) = o && o.then { |m| return m.x }
p a3(Pt.new(3)), a3(nil)
def a4(t) = (t && t.then { |m| return m.year })
p a4(Time.at(0, in: "UTC")), a4(nil)
def a5(r) = r && r.then { |m| if m.first == 1 then return :one else return :other end }
p a5(1..3), a5(2..3), a5(nil)
def a6(o) = o || Pt.new(1).then { |m| return m.x }
p a6(Pt.new(3)).x, a6(nil)
def a7(o) = o ? o.then { |m| return m.x } : Pt.new(8)
p a7(Pt.new(3)), a7(nil).x
def a8(b) = b.each { |s| s.match(/(\d+)/) { |m| return m[1].to_i } }
p a8(%w[a b12 c3]), a8(%w[x])
