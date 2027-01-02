# A top-level def is Object's private method: its UnboundMethod binds to another object, which is the self it runs with.
def five = 5
def text = self.to_s
def outer = text
def add(a, b = 2, *r, k: 0) = [a, b, r, k]
def held = @v
def twice = yield(1) * 2
class A
  def initialize(v) = @v = v
  def to_s = "A#{@v}"
  def go = method(:text).unbind.bind(self).call
end

p method(:text).unbind.bind(7).call
p method(:outer).unbind.bind(:a).call
p method(:held).unbind.bind(A.new(3)).call
u = method(:text).unbind
p u.bind(7).call, u.bind("s").call, u.bind([1]).call, u.bind(A.new(4)).call, u.bind(self).call
p u.bind(7).receiver, u.owner, A.new(5).go

p method(:five).unbind.bind_call(A.new(1)), method(:five).unbind.bind_call(self)
p method(:add).unbind.bind_call(A.new(1), 1), method(:add).unbind.bind_call(7, 1, 3, 4, k: 5)
p u.bind_call(7), u.bind_call(A.new(6)), method(:held).unbind.bind_call(A.new(7))
p method(:twice).unbind.bind_call(7) { |x| x + 1 }
p text, outer, five

m = method(:add).unbind.bind(self)
p m.to_proc.call(1), [1, 2].map(&m)
p [1].map { method(:add).unbind.bind(self) }[0].call(2)
p method(:add).unbind.bind(A.new(1)).to_proc.call(3)
