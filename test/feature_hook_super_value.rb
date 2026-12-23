# A mixin hook that reads the value of its super (`x = super`) is called by
# include, prepend and extend, and the value is Module's answer: the module
# for append_features and prepend_features, the object for extend_object.
module Feature
  def self.prepend_features(base)
    puts "prepend_features #{base}"
    x = super
    p x
    x
  end
  def self.append_features(base)
    puts "append_features #{base}"
    x = super
    p x
    x
  end
  def hi = :hi
end
module Ext
  def self.extend_object(base)
    puts "extend_object #{base}"
    y = super
    p y
    y
  end
  def ho = :ho
end

class A
  include Feature
end
class B
  prepend Feature
end
class C
  extend Ext
end
p A.include?(Feature), B.ancestors.first, A.new.hi, C.ho
