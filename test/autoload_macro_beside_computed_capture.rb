# A class method that defines a method from its argument, beside Methods taken by a name the run gives: the capture only
# might name the class method, which is no call of it. The classes that use it are autoloaded.
autoload :Base, File.expand_path("autoload_macro_beside_computed_capture/base.rb", __dir__)
autoload :One, File.expand_path("autoload_macro_beside_computed_capture/one.rb", __dir__)
class Wrap
  def initialize(body) = @body = body
  def method_missing(name, *args, &block) = @body.__send__(name, *args, &block)
  def respond_to_missing?(name, priv = false) = @body.respond_to?(name, priv)
end
def capture(x, name) = x.method(name)
p capture([Base, 1].last, "to_#{"s"}").call
p One.new.options, Base.new.options
p Wrap.new([1, 2]).first
