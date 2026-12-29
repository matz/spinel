# The class of an arithmetic sequence (a blockless step), a chain and a product is a
# subclass of Enumerator: its superclass, ancestors, is_a?, method_defined? and
# respond_to? answer as CRuby does, for a typed slot and a boxed one.
s = (1..10).step(3)
c = [1].each.chain([2])
pr = Enumerator.product([1], [2])
[s, c, pr].each do |e|
  p e.class
  p e.class.ancestors
  p e.class.superclass
  p e.is_a?(Enumerable), e.is_a?(Enumerator), e.kind_of?(Enumerable)
  p e.class.include?(Enumerable)
  p e.class < Enumerator, e.class <= Enumerable
  p Enumerable === e
  p e.respond_to?(:each), e.respond_to?(:map), e.respond_to?(:next), e.respond_to?(:size)
end
p s.respond_to?(:begin), s.respond_to?(:step), s.respond_to?(:exclude_end?)
p s.class.method_defined?(:each), s.class.method_defined?(:begin), s.class.method_defined?(:map)
