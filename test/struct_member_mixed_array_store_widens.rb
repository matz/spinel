# A store of another kind into the Array a Struct's member may hold beside
# another value (`S.new(c ? %w[t] : 2)`) makes that Array the general one,
# as it does an instance variable's, whichever way the member got it: the
# constructor's argument, a keyword, `[]`, or the member's own writer. An
# attribute an outside call writes does the same.
yes = ARGV.empty?

SmsA = Struct.new(:d)
a = SmsA.new(yes ? %w[t] : 2)
a.d << :s
p a.d

SmsB = Struct.new(:d)
y = %w[a]
b = SmsB.new(yes ? y : 2)
b.d.push(:s, 1.5)
p b.d, y

SmsC = Struct.new(:d)
c = SmsC.new([1])
SmsC.new("x")
c.d << "s"
p c.d

SmsD = Struct.new(:d, keyword_init: true)
d = SmsD.new(d: yes ? [1] : nil)
d.d[0] = "s"
p d.d

SmsE = Struct.new(:d)
e = SmsE[yes && [1.5]]
e.d.unshift("s")
p e.d

SmsF = Struct.new(:d)
f = SmsF.new(1)
f.d = yes ? [3] : 3
f.d << nil
p f.d

SmsG = Struct.new(:d) do
  def add(x) = d << x
end
g = SmsG.new(yes ? [1] : 2)
g.add("s")
p g.d

SmsH = Data.define(:d)
h = SmsH.new(d: yes ? "a b".split : 2)
h.d << 7
p h.d

class SmsK
  attr_accessor :d
end
k = SmsK.new
k.d = yes ? [1] : 2
k.d << "s"
p k.d
m = SmsK.new
z = [2]
m.d = z
m.d << :t
p m.d, z
