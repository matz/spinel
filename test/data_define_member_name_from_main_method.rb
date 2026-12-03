# Data.define and Struct.new with a member name a method of main answers:
# the method's one expression names the member, as the literal does.
def name = :n
def other_name
  :w
end
def label = "s"
def picked = [:p, :q][1]

D = Data.define(name)
p D.members
p D.new(n: 4)
p D.new(5).n

E = Data.define(name, other_name, :z)
p E.members
p E.new(1, 2, 3)

S = Struct.new(:a, label, picked)
s = S.new(1, 2, 3)
s.s = 9
p s
p S.members

K = Struct.new(self.name, keyword_init: true)
p K.new(n: 7).n
