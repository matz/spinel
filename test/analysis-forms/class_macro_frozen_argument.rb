# An Array a macro argument freezes keeps its frozen state where the call's
# statements write it anew; `items.freeze` as a statement of the macro's body
# runs where the call stands, so the object the body saves is frozen too;
# `reverse` of a frozen Array is a new Array, not frozen.
class C
  def self.f(names)
    @names = names
    names.each { |n| attr_accessor n }
  end
  f [:a, :b].freeze
  def self.names = @names
end
class D
  def self.g(*items)
    items.freeze
    @saved = items
    items.each { |n| attr_accessor n }
  end
  g :c, :d
  def self.saved = @saved
end
class E
  def self.f(names)
    @names = names
    names.each { |n| attr_accessor n }
  end
  f [:a, :b].freeze.reverse
  def self.names = @names
end
p C.instance_methods(false).sort, C.names.frozen?
p D.instance_methods(false).sort, D.saved.frozen?, D.saved
p E.instance_methods(false).sort, E.names.frozen?, E.names
