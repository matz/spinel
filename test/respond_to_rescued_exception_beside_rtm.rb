# respond_to? on a rescued exception, in a program where another class
# defines respond_to_missing?: the exception's methods and Exception's own
# respond_to_missing? (false) answer, and the class's def answers for its
# instances
class W
  def respond_to_missing?(name, include_private = false) = name == :zz
end

def f(name, all)
  raise LoadError, "x"
rescue LoadError => e
  e.respond_to?(name, all)
end

p f(:message, false)
p f(:zz, false)
p f(:zz, true)
p f(:initialize, true)
p W.new.respond_to?(:zz)
p W.new.respond_to?(:yy)
