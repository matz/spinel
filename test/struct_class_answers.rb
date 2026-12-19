# A Struct class's answers that depended on more than its members: the hash
# of an instance includes its class, keyword_init: takes any truthy value,
# and the block of Struct.new / Data.define hands the class to its parameter.
S1 = Struct.new(:x)
S2 = Struct.new(:y)
a = S1.new(1); b = S2.new(1); c = S1.new(1)
p a == b, a == c
p a.hash == b.hash, a.hash == c.hash
h = { a => :a }
p h[b], h[c]
p [a, b, c].uniq.size
D1 = Data.define(:v)
D2 = Data.define(:v)
p D1.new(1).hash == D2.new(1).hash, D1.new(1).hash == D1.new(1).hash

K1 = Struct.new(:arg, keyword_init: 1)
K2 = Struct.new(:arg, keyword_init: "")
K3 = Struct.new(:arg, keyword_init: true)
K4 = Struct.new(:arg, keyword_init: false)
K5 = Struct.new(:arg, keyword_init: nil)
K6 = Struct.new(:arg)
p K1.keyword_init?, K2.keyword_init?, K3.keyword_init?, K4.keyword_init?, K5.keyword_init?, K6.keyword_init?
p K1.new(arg: 5).arg
begin
  K1.new(5)
rescue ArgumentError => e
  puts "ArgumentError"
end

given = nil
Named = Struct.new(:attr) do |bp|
  given = bp
  def twice; attr * 2; end
end
p Named.equal?(given), Named.new(2).twice
given2 = nil
klass = Struct.new(:attr) do |bp|
  given2 = bp
end
p klass.equal?(given2)
given3 = nil
Point = Data.define(:x) do |bp|
  given3 = bp
end
p Point.equal?(given3)

# the class Ruby sees: an instance given a singleton method is still of its
# Struct class, and hashes as its plain siblings do
s1 = S1.new(7); s2 = S1.new(7)
def s1.extra; :extra; end
p s1.extra, s1.class.equal?(S1), s1.hash == s2.hash
# any truthy literal: a Rational too
KR = Struct.new(:arg, keyword_init: 1r)
p KR.keyword_init?
# an inherited method's hash is the instance's: the salt is the object's
# class, not the class the method was written in
SB = Struct.new(:x) do
  def own_hash; hash; end
end
class SC < SB; end
sc = SC.new(1)
p sc.own_hash == sc.hash, sc.hash == SB.new(1).hash, { sc => :sc }[[sc, "pad"][0]]
