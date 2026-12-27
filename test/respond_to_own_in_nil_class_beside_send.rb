# A send or a method object of a written name that declares nothing leaves
# NilClass's own respond_to? in force on a value that may be nil.
class Caller
  def go(o) = [o.send(:to_s), o.__send__("inspect"), o.public_send(:nil?), o.method(:to_s).call]
end

class NilClass
  def respond_to?(n, all = false) = n == :zz || super
end

x = [nil, 1][ARGV.size]
y = [nil, 1][ARGV.size + 1]
p x.respond_to?(:zz), x.respond_to?(:nope), x.respond_to?(:to_a)
p y.respond_to?(:zz), y.respond_to?(:succ)
p Caller.new.go(x), Caller.new.go(y)
