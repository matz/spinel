# a respond_to_missing? reading through [], which asks respond_to? of a boxed
# key, is a cycle the C compiler must not be told to inline
class Opt < Hash
  def respond_to_missing?(n, p) = !!self[n]
  def [](k) = super((k.respond_to?(:to_sym) ? k.to_sym : k))
  def method_missing(m, a = nil) = absent(m)
end
o = Opt.new
o[:x] = 1
h = Hash.new { |_, k| o[k] }
p h[:x], o.respond_to?(:x), o.respond_to?(:q)
