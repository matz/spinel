def pass_value(x = p(:default))
  block_given? ? yield : x
end

def no_block(y)
  yield
  nil
end

p pass_value(&(p(:effect); nil))
p pass_value(3, &no_block(7) { p :nested })
p pass_value(p(:arg), &(p(:after); nil))

def outer
  pass_value(1, &(yield; nil))
end
p outer { p :here }

class Holder
  def initialize(&block)
    p block.nil?
  end
end
Holder.new(&(p(:constructor); nil))

def with_keyword(i:)
  yield if block_given?
  p i
end
a = {i: 1}
with_keyword(**a, &(a.clear; nil))

class Parent
  def call(x)
    yield if block_given?
    p x
  end
end
class Child < Parent
  def call(x)
    super(x, &(yield; nil))
  end
end
Child.new.call(2) { p :caller }
