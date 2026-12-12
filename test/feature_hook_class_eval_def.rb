module Feature
  def self.append_features(base)
    base.class_eval do
      def self.reinclude; include Feature; end
      def foo; :foo; end
    end
    super
  end
end

module Wrapped
  class << self
    def prepend_features(base)
      base.class_eval do
        def wrapped; [:wrapped, name_of_base]; end
        def name_of_base; self.class.name; end
      end
      super
    end
  end

  def hi = :wrapped_hi
end

module NoSuper
  def self.append_features(base)
    base.class_eval do
      def only_defined; :only_defined; end
    end
  end
end

class First; include Feature; end
class Second; include Feature; end
class Third; prepend Wrapped; def hi = :third; end
class Fourth; include NoSuper; end

p First.new.foo
p Second.new.foo
p First.respond_to?(:reinclude)
p Third.new.wrapped
p Third.new.hi
p Third.ancestors.first
p Fourth.new.only_defined
p Fourth.include?(NoSuper)
