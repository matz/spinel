# A method whose call sites' blocks all answer an Integer returns it
# unboxed, whatever blocks the program hands its other methods.
class Tree
  include Enumerable
  def initialize(v, l = nil, r = nil) = (@v = v; @l = l; @r = r)
  def each(&b)
    @l.each(&b) if @l
    yield @v
    @r.each(&b) if @r
  end
end

def last_of(n, &b)
  return last_of(n - 1, &b) if n > 0
  1.then { yield n }
end

def pass_on(n, &b)
  return pass_on(n - 1, &b) if n > 0
  yield
end

t = Tree.new(4, Tree.new(2, Tree.new(1), Tree.new(3)), Tree.new(5))
p t.inject(0) { |a, x| a + x } + 1
p t.find { |x| x > 1 }
sum = 0
t.each { |v| sum += v }
t.each { |v| puts v }
p sum
p last_of(2) { |z| z + 7 } + 1
p pass_on(1) { "s" }, pass_on(1) { 3 }
