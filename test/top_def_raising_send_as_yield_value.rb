# A top-level method whose only answer is a public_send of a private
# top-level def raises wherever it runs; sent to another object inside a
# block whose value a yield hands back, it is typed as that def's answer
# and compiles, and the rescue around the yield sees CRuby's NoMethodError.

def priv = [:priv, self.class]
def priv1(x) = [:priv1, x, self.class]
def ps4 = public_send(:priv)
def ps5 = self.public_send(:priv)
def ps6(x) = public_send(:priv1, x)
def lvl2 = ps5
def lvl3 = lvl2

def tryit
  yield
rescue NoMethodError => e
  e.message[0, 60]
end
def fwd(&b) = tryit(&b)

p tryit { "z".send(:ps4) }
p tryit { 3.send(:ps5) }
p tryit { nil.send(:ps5) }
p tryit { :s.send(:ps6, 1) }
p tryit { 2.5.send(:lvl3) }
p tryit { ps5 }
p fwd { "q".send(:ps5) }
p [tryit { "a".send(:ps5) }, tryit { 1.send(:ps4) }]
v = tryit { ps6(:k) }
p v
r = (v ? tryit { 7.send(:ps5) } : nil)
p r
p((begin; "z".send(:ps5); rescue NoMethodError => e; e.message[0, 50]; end))
