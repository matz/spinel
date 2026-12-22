# A method the runtime also calls back by name (`call`) reached through a Method
# object, an alias's, or a send of a computed name: its parameter takes what
# those calls hand on, beside the direct call's.
class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
end

class C
  def tagged = 3
end

class Log
  def initialize = @l = []
  def call(x) = @l << x.tagged
  def l = @l
end

class Sent
  def initialize = @l = []
  def call(x) = @l << x.tagged
  def l = @l
end

class Aliased
  def initialize = @l = []
  def call(x) = @l << x.tagged
  alias_method :push, :call
  def l = @l
end

module Tool
  def self.call(x) = x.tagged
end

def give = yield(C.new)

g = Log.new
g.call(A.new)
m = g.method(:call)
m.call(B.new)
give(&m)
p g.l

s = Sent.new
s.call(A.new)
s.send([:call][0], C.new)
p s.l

a = Aliased.new
a.call(A.new)
a.method(:push).call(C.new)
p a.l

p Tool.call(A.new)
p give(&Tool.method(:call))
