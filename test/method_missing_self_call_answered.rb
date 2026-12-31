# A call on self that the class answers itself never gets to method_missing, so it hands no forwarding method_missing
# its name: a class method of that name is not run by one.
class Rule
  DEFAULTS = { mode: :plain }
  attr_reader :options
  def self.default_options(options)
    define_method(:default_options) { super().merge(options) }
  end
  def default_options = DEFAULTS
  def initialize(options = {})
    @options = default_options.merge(options)
  end
end
class Origin < Rule
  default_options host: "a"
end
class Token < Origin
  default_options size: 32
end

class Proxy
  def initialize(target) = @target = target
  def respond_to_missing?(name, all = false) = @target.respond_to?(name, all)
  def method_missing(name, *args, &block) = @target.__send__(name, *args, &block)
  ruby2_keywords(:method_missing) if respond_to?(:ruby2_keywords, true)
end

p Rule.new.options, Origin.new.options, Token.new(size: 64).options
targets = [[1, 2], Origin, Token, "abc"]
p Proxy.new(targets[0]).size, Proxy.new(targets[3]).upcase
targets.each { |t| p Proxy.new(t).to_s.empty? }

# a subclass that undefines the method does hand its name on
class Part
  def go = label
  def label = :part
end
class Hole < Part
  undef label
  def initialize = @target = Label.new
  def respond_to_missing?(*) = true
  def method_missing(name, *args) = @target.__send__(name, *args)
end
class Label
  def label = :target
end
p Part.new.go, Hole.new.go
