# A top-level include in a program with an included hook gives the module's methods to every object, as one in a program
# without a hook does, and the hook runs once with Object
module Named
  def self.included(base) = puts("included in #{base}")
  def tag = :tag
end
module Building
  def self.included(base)
    base.class_eval do
      def built = :built
    end
    base.define_method(:made) { :made }
  end
  def plain = :plain
end
module Quiet
  def quiet = :quiet
end
module Elsewhere
  def self.included(base) = puts("elsewhere in #{base}")
  def other = :other
end

class A
  include Elsewhere
  def go = tag
end

def tags(x) = [(x.tag rescue $!.class), x.respond_to?(:tag), x.is_a?(Named)]

p tags(1), tags(A.new), Object.include?(Named)
include Named
p tags(1), tags("s"), tags(nil), tags(A.new), A.new.go, tag, Object.include?(Named)

include Building
p 1.plain, 1.built, "s".made, A.new.made

include Quiet
p 1.quiet, A.new.quiet, A.new.other, (1.other rescue $!.class)
p A.ancestors.first(6)
