# A hash pattern reads a Hash subclass's entries by the subclass's own key? and [].
class Haa < Hash
  def [](k) = "own #{k}"
  def key?(k) = (puts "key? #{k}"; k != :no)
end
h = Haa.new
h[:a] = 1
case h
in {no: 1, b: 2} then p :no
in {a: x} then p x
end
h => {b:}
p b
p((h in {a: Integer}))
p((h in {no:}))
p((h in {a: "own a", b: /b/}))
case h
in {} then p :empty
in Hash => z then p z.class
end
class Ibb < Hash
  def [](k) = super.to_s + "!"
end
i = Ibb.new; i[:a] = 1
case i
in {a: String => s} then p s
end
case i
in {a: Integer => s, **rest} then p s, rest
end
v = [i, {a: 2}, 5]
v.each do |e|
  case e
  in {a:} then p a
  in Integer => n then p n
  end
end
class Jbb < Ibb; end
j = Jbb[a: 3]
case j
in Jbb(a:) then p a
end
case {k: j}
in {k: {a: "3!" => q}} then p q
end
p((Ibb.new in {}))
# string keyed, as an indifferent-access Hash is
class Wcc < Hash
  def []=(k, v)
    super(k.to_s, v)
  end
  def [](k) = super(k.to_s)
  def key?(k) = super(k.to_s)
  private
  def secret = 1
end
w = Wcc.new
w[:name] = "n"; w["size"] = 3
case w
in {name: String => nm, size: Integer => sz} then p nm, sz
end
if w in {name:, size: 1..5}
  p name
end
p((w in {nope:}))
begin
  w => {nope:}
rescue NoMatchingPatternError => e
  p e.class
end
class Ddd < Hash
  def [](k) = 1
  def deconstruct_keys(k) = {z: k}
end
case Ddd.new
in {z:} then p z
end
class Hdd < Hash
  def key?(k) = false
end
h = Hdd[a: 1]
p((h in {a:}))
p h.key?(:a), h[:a]
class Hee < Hash; end
class Hee
  def [](k) = super.to_s * 2
end
module N
  class Gee < ::Hee
    def key?(k) = k == :z || super
  end
end
g = N::Gee[a: 4]
case g
in {a:, z:} then p a, z
end
case Hee[b: 1]
in {b: "11" => w} then p w
end
def f(o)
  case o
  in {t: :x, v:} then [:x, v]
  in {t:} then [:t, t]
  else :none
  end
end
class S2ee < Hash
  def [](k) = k == :t ? super(k)&.to_sym : super(k)
end
p f(S2ee[t: "x", v: 1]), f(S2ee[t: "y"]), f({t: :x, v: 2}), f(S2ee.new), f(3)
