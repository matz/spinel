# `X.class_eval do unless defined?(self.m); def m ... end; end end` beside
# other classes whose instances have m by an attr_accessor, an alias or a
# define_method: self is X there, which has none.
class Options
  attr_accessor :as_doc, :width
  [:height, :depth].each { |n| define_method(n) { n } }
  def shown = "shown"
  alias to_doc shown
end
class Foo; end
def layer
  Foo.class_eval do
    unless defined?(self.as_doc)
      def as_doc(*) = "foo"
    end
    def self.from_doc(h) = [new.class, h]
  end
  Foo.class_eval do
    unless defined?(self.to_doc)
      def to_doc = as_doc
    end
  end
end
def every
  yield
rescue NoMethodError => e
  puts e.message
end
every { p Foo.new.as_doc }
layer
every { p Foo.new.as_doc }
every { p Foo.new.to_doc }
every { p Foo.from_doc(1) }
o = Options.new
o.as_doc = 3
p o.as_doc, o.to_doc, o.height
