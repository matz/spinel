class Formatter
  def left(x)
    [:left, x]
  end

  def right(x)
    [:right, x]
  end
end

def invoke(method, object)
  method.bind_call(object, "forwarded")
end

obj = Formatter.new
m = Formatter.instance_method(:left)
p m.bind_call(obj, 1)
m = Formatter.instance_method(:right)
p m.bind_call(obj, "two")
p m.bind_call(obj, (m = Formatter.instance_method(:left); [3]))
p m.bind_call(obj, nil)
p invoke(m, obj)
p invoke(Formatter.instance_method(:right), obj)
begin
  m.bind_call(Object.new, 4)
rescue TypeError => e
  p e.class
end

# A forwarded call can widen the parameter of another captured method.
# Keep the class of this argument reachable in the widened method.
class Token
  def text = :token
end

class Reader
  def read(value) = value.text
end

read = Reader.instance_method(:read)
p read.bind_call(Reader.new, Token.new)

class OtherToken
  def text = :other
end

class KeywordReader
  def first(x:) = [:first, x.text]
  def second(x:) = [:second, x.text]
end

reader = KeywordReader.new
r = KeywordReader.instance_method(:first)
p r.bind_call(reader, x: Token.new)
r = KeywordReader.instance_method(:second)
p r.bind_call(reader, **{x: OtherToken.new})

def side
  p :block
  proc { :supplied }
end

p m.bind_call(obj, (p :argument; 6), &side)
begin
  m.bind_call(Object.new, (p :wrong_owner; 7), &side)
rescue TypeError
  p :mismatch
end

class WithBlock
  def read(&b) = b.call
end
m = WithBlock.instance_method(:read)
p m.bind_call(WithBlock.new, &side)

# *args is expanded before evaluating &block, even for an indirect target.
def change_args(args)
  args << 2
  proc {}
end
args = [1]
fn = Formatter.instance_method(:left)
fn = Formatter.instance_method(:right) unless ARGV.empty?
p fn.bind_call(obj, *args, &change_args(args))
p args
