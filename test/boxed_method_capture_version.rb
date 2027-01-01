# A Method taken from a value whose class the run gives keeps the definition in force where it was taken, wherever it is
# held until its call; and a value without the method raises, also where the taking method tests the class itself.
def grab(o) = o.method(:sum2)
def grabp(o) = o.public_method(:sum2)
class P
  def sum2(a = 1) = [:p, a]
  def other = 1
end
class Q < P
end
class R
  def sum2(*a, k: 1) = [:r, a, k]
end
ms = [grab(P.new), grab(Q.new), grab(R.new), grabp(P.new), (grab([1]) rescue $!.class)]
p((grab(1) rescue [$!.class, $!.message]))
class P
  def sum2 = :p2
end
class Q
  def sum2(x, y) = [:q, x, y]
end
ms2 = [grab(P.new), grab(Q.new), grab(R.new), grabp(P.new)]
ms.first(4).each { |m| p m.call, m.call(5), m.arity, m.owner, m.name, m.source_location[1], m.receiver.class, m.unbind.class, m.parameters }
ms2.each { |m| p((m.call rescue $!.message), m.arity, m.owner, m.source_location[1], m.parameters) }
p ms[0] == ms[0], ms[0] == ms2[0], ms[0].inspect.sub(/0x\h+/, ""), ms[1].inspect.sub(/0x\h+/, "")
p [1, 2].map(&ms[0]), ms[0].to_proc.call(3), (ms[0] >> ->(x) { x.size }).call
h = { a: grab(P.new) }
p h[:a].call, h[:a].unbind.bind(P.new).call
class Kept
  def held = :p
end
class Rest
  def held = :r
end
$held = []
def keep(o)
  m = o.method(:held)
  $held << m
  m
end
def keep3(o)
  @m = o.method(:held)
  @h = { m: o.method(:held) }
  -> { [@m.call, @h[:m].call] }
end
def keep4(o, x)
  m = x ? o.method(:held) : nil
  m
end
def keep5(o) = [o].map { |q| q.method(:held) }
def keep6(o, &b) = b.call(o.method(:held))
a = [keep(Kept.new), keep(Rest.new)]
c3 = [keep3(Kept.new), keep3(Rest.new)]
d = [keep4(Kept.new, 1), keep4(Rest.new, 1), keep4(Kept.new, nil)]
e = keep5(Kept.new) + keep5(Rest.new)
f = keep6(Kept.new) { |m| m }
g = keep6(Rest.new) { |m| -> { m.call } }
class Kept
  def held = :p2
end
class Rest
  def held = :r2
end
p a.map(&:call), $held.map(&:call), c3.map(&:call)
p d.map { |m| m&.call }, e.map(&:call), f.call, g.call
p keep(Kept.new).call, keep5(Kept.new)[0].call
class One
  def lone(a = 1) = [:p, a]
end
class Two
  def lone(*a, k: 1) = [:r, a, k]
end
def pick(o)
  if o.instance_of?(One)
    o.method(:lone)
  else
    o.method(:lone)
  end
end
p pick(One.new).call, pick(Two.new).call
p((pick(1) rescue [$!.class, $!.message]))
p((pick("s") rescue [$!.class, $!.message]))
p((pick(nil) rescue [$!.class, $!.message]))
