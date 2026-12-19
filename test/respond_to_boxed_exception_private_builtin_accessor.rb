# respond_to? on an exception made through a class value the compiler does
# not see as the constant: a builtin accessor the subclass makes private
# (`private :key`) is hidden, as on the class written directly.
def id(v) = v
class PKE < KeyError; private :key; end
class PNE < NameError; private :name; end

p id(PKE).new("m").respond_to?(:key)
p PKE.new("m").respond_to?(:key)
p id(PKE).new("m").respond_to?(:key, true)
p id(PKE).new("m").respond_to?(:message)
p id(PNE).new("m").respond_to?(:name)
p id(PNE).new("m").respond_to?(:receiver)

c = PKE
c = nil if ARGV.size > 99
p c.new("m").respond_to?(:key)

vals = [id(PKE).new("a"), KeyError.new("b"), id(PNE).new("c"), 5]
vals.each { |v| p [v.class, v.respond_to?(:key), v.respond_to?(:name)] }

class A
  def k = 1
  private :k
end
p id(A).new.respond_to?(:k)
