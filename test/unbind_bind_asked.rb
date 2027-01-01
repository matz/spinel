# A private top-level def whose UnboundMethod is bound again answers no respond_to? and no defined? on another object,
# and is a private method of each class.
def zq = 9
def who = self.class
p method(:zq).unbind.bind(4).call
method(:who).unbind.bind(4).call
p 3r.respond_to?(:who), 2i.respond_to?(:who), proc { 1 }.respond_to?(:who), 1.method(:+).respond_to?(:who)
p 1.method(:+).respond_to?(:zq), 4.respond_to?(:zq), 4.respond_to?(:zq, true)
p 3r.class.private_method_defined?(:who), Integer.private_method_defined?(:who), Integer.method_defined?(:who)
p defined?(proc { 1 }.who), defined?(1.method(:+).who), defined?(1.method(:+).zq), defined?(4.who)
begin
  7.zq
rescue NoMethodError => e
  puts e.message
end
