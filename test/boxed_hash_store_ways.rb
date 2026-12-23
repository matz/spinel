# A store through a box widens the Hashes it reaches by the ways an Array's
# store does: an attr_reader on a receiver of several classes, a global,
# each body of a method defined again, an assignment's value
class A
  attr_reader :data
  def initialize = @data = { "a" => "x" }
end
class B
  attr_reader :data
  def initialize = @data = { "b" => "y" }
end
objs = [A.new, B.new]
objs.each { |o| o.data[:late] = 42 }
p objs.map(&:data)
$g = { "s" => 1 }
$g = nil if ARGV.size > 99
$g[:k] = 2
p $g
class Q
  def pick = { "q" => 1 }
  def pick = { "r" => 2 } if ARGV.size > 99
end
q = Q.new.pick
q[:z] = 3
p q
def put(node, k) = node[k] = [1]
m = put([], 0)
m2 = put(m, 1)
p m, m2
def put2(node, k)
  node[k] = { "w" => 1 }
end
r = put2({}, :a)
put2(r, :b)
p r
class Tree
  def initialize = @root = {}
  def add(node, name)
    node[name] = { :name => name, :kids => 0 }
  end
  ARGV.size > 99 && (def root = [[1]])
  def root = @root
end
t = Tree.new
g = t.add(t.root, "g")
h = t.add(g, "h")
p t.root.keys, g.keys, h
