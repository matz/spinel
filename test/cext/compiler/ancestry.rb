require_relative "ancestry"
module Named
end
class Base
  include Named
end
class Child < Base
end
p Ancestry.parent(Child), Ancestry.parent(Base)
p Ancestry.parent(Object), Ancestry.parent(BasicObject), Ancestry.parent(Integer)
p Ancestry.ancestors(Child).first(3)
p Ancestry.ancestors(Named)
p Ancestry.ancestors(Integer).include?(Comparable)
class Custom < Base
  def self.ancestors = []
  def self.superclass = nil
end
p Ancestry.parent(Custom), Ancestry.ancestors(Custom).first(2)
