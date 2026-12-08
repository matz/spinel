# A __send__ name read out of a table a class method returns, built there
# with an interpolation, reaches a private method of the receiver.
module AttributeMethods
  module ClassMethods
    def define_attribute_methods(attr_name)
      (@proxies ||= {})["#{attr_name}_test"] = ["attribute_#{["test"].first}", [attr_name]]
    end

    def proxy(name) = @proxies && @proxies[name]
  end

  def self.included(base)
    base.extend(ClassMethods)
  end

  def method_missing(method, ...)
    proxy = self.class.proxy(method.name)
    return __send__(proxy[0], "foo") if proxy

    super
  end

  def respond_to_missing?(method, include_private = false)
    self.class.proxy(method.name) ? true : super
  end
end

class M
  include AttributeMethods
  define_attribute_methods "foo"

  private
    def attribute_test(name) = "t #{name}"
end

p M.new.foo_test
p M.new.respond_to?(:foo_test)
begin
  M.new.bar_test
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
