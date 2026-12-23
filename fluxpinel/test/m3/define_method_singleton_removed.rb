# a Method of a class method goes back to its class after remove_method
class X; def self.r? = 1; end
m = X.method(:r?)
X.singleton_class.send(:remove_method, :r?)
p X.respond_to?(:r?)
X.singleton_class.send(:define_method, :r?, m)
p X.r?
class Y < X; end
Y.singleton_class.send(:define_method, :own, Y.method(:r?))
p Y.own
begin
  String.define_singleton_method(:r?, m)
rescue TypeError => e
  p e.message
end
