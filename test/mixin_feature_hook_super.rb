# A feature hook that calls super: the mixin is made at the super, between the hook's statements,
# and the included or prepended hook runs after it. In a body, on a named class, and in class << self.

module Feature
  def self.append_features(base)
    puts "append_features #{base}"
    super
    puts "done #{base}"
  end
  def self.included(base) = puts("included #{base}")
  def foo = :foo
end
module Quiet
  def self.prepend_features(base)
    puts "prepend_features #{base}, not mixed"
  end
  def self.prepended(base) = puts("prepended #{base}")
  def hi = :quiet
end
class A; def hi = :a; end
class B; def hi = :b; end
A.include(Feature)
B.prepend(Quiet)
p A.new.foo, B.new.hi, B.ancestors.first

module Tagged
  class << self
    def append_features(base)
      label = "tag:#{base.name.downcase}"
      super
      base.const_set(:LABEL, label)
    end
    def included(base)
      base.extend(ClassMethods)
    end
  end
  module ClassMethods
    def label = self::LABEL
  end
  def label = self.class.label
end
class Post; include Tagged; end
class Note; include Tagged; end
p Post.label, Note.new.label
