# Struct and Data construction evaluates its arguments left to right: a
# local read ahead of a lambda call that assigns it passes the earlier
# value, also where a member may be nil (a class value's new elsewhere).
def id(v) = v
class Base; end
id(Base).new
v = 1
la = -> { v = 0; 5 }
p Struct.new(:a, :b).new(v, la.call).to_a
S = Struct.new(:a, :b)
v = 1
p S.new(v, la.call).to_a
K = Struct.new(:a, :b, keyword_init: true)
v = 1
p K.new(a: v, b: la.call).to_a
D = Data.define(:a, :b)
v = 1
p D.new(a: v, b: la.call).to_h
v = 1
p D.new(v, la.call).to_h
