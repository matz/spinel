# With `members` and `keyword_init?` defined on Object, a Struct or Data
# class answers its own (its singleton's, ahead of Object's), named by its
# constant or held in a boxed value, and any other class value answers
# Object's method.

class Object
  def members = :obj
  def keyword_init? = :obj_kw
end

S = Struct.new(:x)
K = Struct.new(:x, keyword_init: true)
D = Data.define(:y)
class Sub < Struct.new(:z); end
class P; end
class Q; end

p S.members
p D.members
p Sub.members
p S.keyword_init?
p K.keyword_init?
p D.keyword_init?

[P, Q].each { |k| p k.members }
[P, Q].each { |k| p k.keyword_init? }
[D, P].each { |k| p k.members }
[S, K, D, P].each { |k| p k.keyword_init? }
k = [P, 1][0]
p k.members
p [S, 1][0].members
p [P, nil][0].instance_eval { members }
[0, 1].each { |i| c = i == 0 ? D : P; p c.members }
p S.new(1).members
