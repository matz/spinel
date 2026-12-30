# The class alias takes precedence over an included alias on a boxed receiver.
module Srch
  def at(*args) = "srch #{args.inspect}"
  alias_method :%, :at
  alias_method :find1, :at
end
class Node
  include Srch
  def initialize(n) = @n = n
  attr_reader :n
end
class NodeSet
  include Srch
  include Enumerable
  def initialize(l) = @l = l
  def each(&b) = @l.each(&b)
  def [](i) = @l[i]
  def first = @l[0]
  def at(*args)
    if args.length == 1 && args.first.is_a?(Numeric)
      return self[args.first]
    end
    super
  end
  alias_method :%, :at
  alias_method :find1, :at
end
s = NodeSet.new([Node.new(1), Node.new(2)])
p s.at(0).n, (s % 0).n, s.find1(1).n
p s % "x", s.at("y"), s.find1("z")
def pick(x) = x ? NodeSet.new([Node.new(3)]) : Node.new(4)
p pick(true) % "q", (pick(true) % 0).n, pick(false) % 0, pick(false).at(1)
v = [NodeSet.new([Node.new(5)]), Node.new(6), 7, "a%s"]
v.each { |x| r = x % 2; p(r.is_a?(Node) ? r.n : r) }
module Srch2
  def at(*args) = "srch #{args.inspect}"
  alias_method :<<, :at
  alias_method :+, :at
end
class Node2
  include Srch2
end
class NodeSet2
  include Srch2
  def at(*args)
    return "set" if args.first == 0
    super
  end
  alias_method :+, :at
  def <<(x) = "own"
end
def pick2(x) = x ? NodeSet2.new : Node2.new
p pick2(true) + 0, pick2(false) + 0, pick2(true) << 0, pick2(false) << 0
