# The builtin superclass has no reopening in the load record.
class Text < String
  def to_ary = [1]
  def swap
    def to_ary = [2]
  end
  def require_arg
    def to_ary(value) = [value]
  end
end

def splice(x)
  a = [0, :end]
  a[0, 1] = x
  p a
rescue ArgumentError
  p :arity, a
end

text = Text.new("abc")
x = ARGV.empty? ? text : 42
splice(x)
text.swap
splice(x)
text.require_arg
splice(x)
