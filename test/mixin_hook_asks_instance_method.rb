# A method read as an UnboundMethod off a class held in a variable, where a
# mixin hook asked what the class had before a later include brought it.
module Zero; def two = 0; end
module Two; def two = 2; end
module Asks; def self.included(b) = p(b.include?(Two)); end

class Plain; include Asks; include Two; end
class Behind; include Zero; include Asks; include Two; end
class Own; include Asks; include Two; def two = 7; end
class Base; def two = 5; end
class Below < Base; include Asks; include Two; end

def look(k) = k.instance_method(:two)
p look(Plain).name
[Plain, Behind, Own, Below].each { |k| p look(k).bind(k.new).call }

class Added
  def self.method_added(name) = p([name, method_defined?(:two)])
  include Asks
  def one = 1
  include Two
end
p look(Added).bind(Added.new).call

# Extends behind a hook that asks, beside a builtin's module.
module Ext0; def e0 = :e0; end
module Ext1; def e1 = :e1; end
class Many
  include Asks
  extend Comparable
  extend Ext0
  extend Ext1
end
p Many.e0, Many.e1, Many.is_a?(Comparable)
p((Many.e2 rescue $!.class))
