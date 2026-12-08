# include, prepend and extend call the module's append_features, prepend_features and extend_object.

module Hooks
  def append_features(base)
    puts "append_features #{base}"
    super
  end
end

module Feature
  extend Hooks

  def self.prepend_features(base)
    puts "prepend_features #{base}"
    super
  end

  def self.extend_object(obj)
    puts "extend_object #{obj}"
    super
  end
end

class A
  include Feature
end

class B
  prepend Feature
  extend Feature
end

module Named
  extend Hooks
  def name_of = self.class.name
end

class C
  include Named
end

p A.include?(Feature), B.ancestors.first
p C.new.name_of
