# An extended Hash answered by a method, by each way the program can enter that method: an alias, super, send,
# an attribute reader, a delegator, a module mixed in, a def on one object, ||= on an index.
require "forwardable"
module M
  def hi = size + 40
end
class C
  attr_reader :h
  alias hh h
  def initialize
    @h = { a: 1 }
    @h.extend M
  end
  def get = @h
  def [](k) = @h
  def []=(k, v); end
  def each
    yield 1
    @h
  end
  alias a1 get
  alias a2 a1
end
class D < C
  def get = super
end
class E < C
  def get
    x = super()
    x
  end
end
class W
  extend Forwardable
  def_delegator :@c, :h, :g
  def initialize = @c = C.new
end
c = C.new
p c.a2.hi, c.hh.hi, c.send(:get).hi, c.send(:h).hi, D.new.get.hi, E.new.get.hi, W.new.g.hi
z = (c[1] ||= 3)
p z.hi
r = (for x in c do; end)
p r.hi

class B
  def get = [1]
end
module R
  def get = @h
end
class F < B
  include R
  def initialize
    @h = { a: 1, b: 2 }
    @h.extend M
  end
end
p F.new.get.hi

class G
  def get = [1]
  def run = get
end
g = G.new
def g.get
  h = {}
  h.extend M
  h
end
p g.run.hi
