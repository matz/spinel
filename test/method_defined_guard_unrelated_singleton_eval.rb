# A receiverless module_eval or define_method in another class's own
# singleton method cannot define anything on Time or on a class outside
# that one's subclasses, so it leaves their method_defined? guards to be
# decided at compile time (net/protocol's Protocol.protocol_param, loaded
# before time.rb's `unless method_defined?(:xmlschema)`).

class Proto
  def self.param(name, val)
    module_eval("def #{name}; #{val}; end")
  end
end

class Time
  unless method_defined?(:xmlschema)
    def xmlschema(fraction_digits = 0) = "user xmlschema"
  end
  alias iso8601 xmlschema unless method_defined?(:iso8601)
end

class Widget
  unless method_defined?(:label)
    def label = "static label"
  end
end

# The mutator's own subclass: its guard is decided at compile time too,
# because Proto.param is never called before the guard.
class Gadget < Proto
  unless method_defined?(:size)
    def size = "static size"
  end
end

t = Time.at(0).utc
puts t.xmlschema
puts t.iso8601
puts Widget.new.label
puts Gadget.new.size
puts Proto.new.respond_to?(:size)
