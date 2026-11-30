# A bound Method of a def its receiver's class inherits inspects with the
# receiver's class ahead of the def's (`K(B)#x`), whether a lookup or a
# bind made it; a super_method's and an UnboundMethod's name the def's
# class alone, as in CRuby
class B; def x = 1; def m = :b; end
class K < B; def m = [:k, super]; end
def shown(m) = m.inspect.sub(/ \S+:\d+>\z/, ">")
puts shown(K.new.method(:x))
puts shown(B.instance_method(:x).bind(K.new))
puts shown(B.instance_method(:x).bind(B.new))
puts shown(K.instance_method(:x))
puts shown(K.new.method(:m).unbind.super_method.bind(K.new))
puts shown(K.new.method(:m).super_method)
puts shown(K.new.method(:m))
