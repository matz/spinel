# A super into an Object method that spreads more than one list, or passes
# arguments after a splat, counts every argument the lists spread.
class K
  def freeze(*a); super(*a, *a); end
  def inspect(*a); super(*a, *a); end
  def frozen?(*a, b); super(*a, *b); end
  def is_a?(x, *a); super(x, *a, *a); end
end
p K.new.freeze.frozen?([])
p((K.new.freeze(1) rescue [$!.class, $!.message]))
p K.new.inspect.start_with?("#<K")
p((K.new.inspect(1, 2) rescue [$!.class, $!.message]))
p K.new.is_a?(K)
p((K.new.is_a?(K, 1) rescue [$!.class, $!.message]))
