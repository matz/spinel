# Another class's own `[]` takes `self.class[...]` as written, and an Array or
# Hash subclass beside it still builds one of its class.
class Own
  def self.[](*a, **k) = [a, k]
  def splat(l) = self.class[*l]
  def keys = self.class[a: 5]
end
p Own.new.splat([1, 2, 3]), Own.new.keys

class Opts < Hash
  def splat(l) = self.class[*l]
  def keys = self.class[a: 5]
end
p Opts.new.splat([1, 2]), Opts.new.keys, Opts.new.keys.class
