# respond_to? asks a builtin class's respond_to_missing? that a method
# body defines twice (a class_eval's block, then another in an ensure, as
# Active Support's string_inquirer_test.rb does): each def from where it
# has run, and Kernel's false before either has.
class Patch
  def go
    String.class_eval do
      def respond_to_missing?(name, include_private = false) = (name == :bar) || super
    end
    p "hello".respond_to?(:bar), "hello".respond_to?(:baz)
  ensure
    String.class_eval do
      def respond_to_missing?(name, include_private = false) = super
    end
  end

  def again
    Array.class_eval do
      def respond_to_missing?(name, include_private = false) = name.end_with?("!") || super
    end
    p [1].respond_to?(:go!), [1].respond_to?(:go)
  ensure
    Array.class_eval do
      def respond_to_missing?(name, include_private = false) = name == :after || super
    end
  end
end

p "hello".respond_to?(:bar), [1].respond_to?(:go!)
Patch.new.go
p "hello".respond_to?(:bar)
Patch.new.again
p [1].respond_to?(:go!), [1].respond_to?(:after)
Patch.new.go
p "hello".respond_to?(:bar), "hello".respond_to?(:upcase)
