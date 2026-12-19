# A class method that keeps its block and evals a text for the method it
# names: the block is kept as a Proc, and the text's
# `remove_method(key) if method_defined?(key, false)` ahead of the def reads
# the method's parameter.
class Options
  def self.memoized(key, &block)
    unless block
      raise ArgumentError, "#memoized must be called with a block"
    end

    memoized_attributes[key.to_sym] = block
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def #{key}() self[:#{key}]; end
    RUBY
  end

  def self.memoized_attributes
    @memoized_attributes ||= {}
  end

  def initialize(values = {})
    @values = values
  end

  def [](key)
    if (method = self.class.memoized_attributes[key])
      @values[key] ||= instance_eval(&method)
    else
      @values[key]
    end
  end

  def scheme = "http"
end

class ProxyOptions < Options
  def user = :replaced
  def port = 8080

  memoized(:user) { "#{scheme}-user" }
  memoized(:password) { "#{scheme}-secret" }
  memoized(:host) { nil }
end

o = ProxyOptions.new(host: "proxy.example")
p o.user, o.password, o.host, o.port
p ProxyOptions.new(user: "given").user
p ProxyOptions.memoized_attributes.keys
p ProxyOptions.memoized_attributes[:user].class, ProxyOptions.memoized_attributes[:user].lambda?
p ProxyOptions.instance_methods(false).sort
p ProxyOptions.instance_method(:password).source_location[1]

# literal names in the text, and a block the method only tests
class Flags < Options
  def self.flag(name, &block)
    raise ArgumentError, "block" unless block
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(:#{name}) if method_defined?(:#{name}, false)
      def #{name}() :#{name}; end
    RUBY
  end

  def verbose = :old
  flag(:verbose) { 1 }
  flag(:quiet) { 2 }
end
p Flags.new.verbose, Flags.new.quiet
