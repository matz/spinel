# A block kept in an Array and run by instance_exec on an object with a method_missing: a bare `push(1)` in it is
# Object's method (a top-level def, or one written in Object), and the names that method's body leaves open reach the
# object's method_missing.
class Example
  def initialize = @lets = {notice: 1}
  def method_missing(name, *args) = @lets.key?(name) ? @lets[name] : super
  def respond_to_missing?(name, all = false) = @lets.key?(name) || super
end

BLOCKS = []
def it(&block) = BLOCKS << block
def group(&block) = block.call

def push(n) = notice + n

class Object
  private def append(n) = notice - n
end

it { push(1) }
it { append(1) }
it { [1, 2].map { |n| push(n) } }

BLOCKS.each { |block| p Example.new.instance_exec(&block) }
p [1].push(2)
