# `new` on a class held in a value, for a class made at run time whose superclass has a `new` of its own: the method
# runs on the class held, with and without keywords
class Frag
  attr_reader :doc, :a
  def self.new(doc, *rest, **kw, &block)
    f = super(doc)
    f.fill(rest, kw)
    f
  end
  def initialize(doc) = @doc = doc
  def fill(rest, kw) = @a = [self.class.name, rest, kw]
end
class HFrag < Frag; end
class Doc
  attr_reader :v
  class << self
    def new(*args)
      d = allocate
      d.set(self.name.to_s, args)
      d
    end
  end
  def set(n, a) = @v = [n, a]
end
class HDoc < Doc; end
class T
  def klass; @k ||= Class.new(HFrag) { def extra = 1 }; end
  def dk; @d ||= Class.new(HDoc) { def extra = 2 }; end
  def go(k, *) = k
end
class Other
  attr_reader :x
  def initialize(a, b = 0, c = 1) = @x = [a, b, c]
end
f = T.new.klass.new("d", "tags", o: 1)
p f.doc, f.a[0], f.a[1], f.a[2][:o], f.extra
g = T.new.dk.new("u", 2)
p g.v, g.extra
ks = [HFrag, HDoc, Other, T.new.klass, T.new.dk]
ks.each do |k|
  o = k.new("q", "w", "e")
  p o.is_a?(Frag) ? o.a.first(2) : o.is_a?(Doc) ? o.v : o.x
end
