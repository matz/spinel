# A refinement no `using` activates has no effect: its methods are neither
# the refined class's nor the module's own (a module nested in another, two
# refines in one body, of a core class and of the program's, the last one's
# value read by nothing). A method that sends a name it is given cannot
# activate one: CRuby raises for a `using` a method runs.
module IntegerExt
  refine Integer do
    def to_time
      Time.at(self)
    end
  end
end
class Point; end
module Outer
  module StringExt
    refine String do
      def shout = upcase + "!"
    end
    refine Point do
      def x = 1
    end
  end
end
class Integer
  def to_time = :own
end
class Fwd
  def initialize(o) = @o = o
  def method_missing(name, *args) = @o.send(name, *args)
  def respond_to_missing?(name, priv = false) = @o.respond_to?(name, priv)
end
p IntegerExt.instance_methods, IntegerExt.private_instance_methods(false), IntegerExt.class
p Outer::StringExt.instance_methods, "a".respond_to?(:shout), Point.new.respond_to?(:x), 1.to_time
p Fwd.new(5).succ
