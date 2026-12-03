# A push through `const_get` of a name known only at run time stores into
# the constant that name resolves to: a typed Array it reaches becomes the
# general Array, as a push through the literal name does.
M = ["m"]
nm = "M"
Object.const_get(nm) << 3
p M

N = [1]
nn = "N"
Object.const_get(nn).push("x")
p N

module Reg
  LIST = [+"a"]
  NUMS = [1, 2]
  NAME = "reg"
  def self.add(n, v) = const_get(n) << v
end
Reg.add(:LIST, 7)
Reg.add("NUMS", :z)
p Reg::LIST, Reg::NUMS, Reg::NAME

F = [1.5]
G = [2]
%w[F G].each { |k| Object.const_get(k).push(nil) }
p F, G

H = [10]
hn = "H"
Object.const_get(hn)[3] = "q"
p H

S = [+"s"]
sn = "S"
Object.const_get(sn).concat([1, :k])
p S
