# bind and bind_call are UnboundMethod's: on a Method (a bound lookup, its
# super_method, a bind's answer) they raise NoMethodError, after the
# arguments have run, as in CRuby
class B; def m = :b; end
class K < B; def m = [:k, super]; def x(a = 1) = a; end
m = K.new.method(:m)
p((m.bind(puts("arg") || K.new) rescue $!.message))
p((m.bind_call(K.new) rescue $!.message))
p((K.new.method(:m).super_method.bind(K.new) rescue $!.message))
u = K.instance_method(:m)
p u.bind(K.new).call, u.bind_call(K.new)
p((u.bind(K.new).bind(K.new) rescue $!.message))
p K.new.method(:m).unbind.class, K.new.method(:m).unbind.bind(K.new).call
p K.new.public_method(:x).class
p((K.new.public_method(:x).bind(K.new) rescue $!.message))
# past the chain's end the super_method is nil: nil's NoMethodError
p((K.new.method(:m).super_method.super_method.bind(K.new) rescue $!.message))
