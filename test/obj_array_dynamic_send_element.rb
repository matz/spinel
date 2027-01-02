# A value a send by a run-time name answers, put in an Array that began with one
# object, is read back as what it is

class Leaf; end
class Sub
  attr_reader :left
  def initialize(l) = @left = l
  def flat
    nodes = []
    stack = [self]
    until stack.empty?
      node = stack.pop
      if node.is_a?(Sub)
        stack.push(node.left)
      else
        nodes << node
      end
    end
    nodes
  end
end
def mk_a = Leaf.new
def mk_b = Sub.new(mk("a"))
def mk(k) = send("mk_#{k}")
p mk("b").flat.map(&:nil?)
p mk("b").left.class

class Node
  attr_accessor :kids, :parent
  def initialize(*k) = (@kids = k; k.each { |x| x.parent = self if x.is_a?(Node) })
  def walk
    q = [self]
    out = []
    while (n = q.shift)
      if Node === n
        q.concat(n.kids)
        out << :node
      else
        out << n
      end
    end
    out
  end
  def walk2
    q = []
    q.unshift(self)
    out = []
    while (n = q.shift)
      if n.respond_to?(:kids)
        q.insert(0, *n.kids)
        out << :node
      else
        out << n
      end
    end
    out
  end
  def walk3
    q = [self]
    q[1] = kids.first
    q.map(&:class)
  end
end
def b(k, *a) = send("b_#{k}", *a)
def b_num(n) = n
def b_str(n) = n.to_s
def b_node(*a) = Node.new(*a)
t = b("node", b("num", 1), b("node", b("str", 2)), b("num", 3))
p t.walk, t.walk2, t.walk3
