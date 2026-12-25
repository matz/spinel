# respond_to_missing?(...) hands the name and include_all on: no call names
# it, respond_to? makes the two.
class Proxy
  def initialize(c) = (@c = c)
  def respond_to_missing?(...) = @c.respond_to?(...)
  def method_missing(m, *a) = @c.__send__(m, *a)
end

p Proxy.new("abc").respond_to?(:upcase)
p Proxy.new("abc").respond_to?(:zork)
p Proxy.new("abc").respond_to?("upcase")
p Proxy.new("abc").upcase
p Proxy.new("abc").method(:upcase).call
[Proxy.new("a"), Proxy.new([1])].each { |x| p x.respond_to?(:upcase), x.respond_to?(:size) }

class Hidden
  private def sec = 1
end
p Proxy.new(Hidden.new).respond_to?(:sec)
p Proxy.new(Hidden.new).respond_to?(:sec, true)

class Klass
  def self.respond_to_missing?(...) = [1].respond_to?(...)
end
p Klass.respond_to?(:size), Klass.respond_to?(:zork)

class Named
  def respond_to_missing?(...) = named(...)
  def named(name, _include_all) = name == :yo
end
p Named.new.respond_to?(:yo), Named.new.respond_to?(:no)
