# A Method of one of Object's methods (equal?, is_a?, respond_to?, !, ...)
# taken on a class or module value, and `!` on true, false and nil, calls
# the method and answers its owner.
class K; end
module Mo; end
module M
  p freeze.method(:equal?).call(self)
end
[K, Mo, Integer, Comparable].each do |k|
  e = k.method(:equal?)
  p e.call(k), e.call(1), e.arity, e.receiver == k, e.name
  p k.method(:is_a?).call(Module), k.method(:instance_of?).call(Class), k.method(:nil?).call
  p k.method(:respond_to?).call(:name), k.method(:!=).call(K), k.method(:!).call
  p k.method(:instance_variables).call, k.method(:itself).call == k
end
p K.method(:equal?).owner, K.method(:!).owner
p true.method(:!).call, nil.method(:!).call, [true, false][ARGV.size].method(:!).call
p Object.const_defined?(:NO_SUCH_CONST_X).method(:!).call
