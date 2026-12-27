# The Array an ivar holds is an empty `[]` in the class and is filled through a
# receiver known only at run time: the Enumerator made from it is typed late.
class Leaf
  attr_reader :value

  def initialize(value) = @value = value
end

class Seq
  attr_reader :children

  def initialize = @children = []
end

class Doc
  attr_accessor :children

  def initialize = @children = []
end

class Builder
  attr_reader :root

  def initialize
    @root = Doc.new
    @open = [@root]
  end

  def add(value) = @open.last.children << Leaf.new(value)

  def nest
    s = Seq.new
    @open.last.children << s
    @open << s
  end
end

def vals(x)
  case x
  when Array then x.map { |e| vals(e) }
  when Hash then x.to_a.map { |e| vals(e) }
  when Leaf then x.value
  else x
  end
end

def to_h_pairs(n) = n.children.each_slice(2).to_h
def to_h_block(n) = n.children.each_slice(2).to_h { |k, v| [k.value, v.value] }
def to_h_one(n) = n.children.each_slice(2).to_h { |k| [k.size, 1] }
def to_h_size(n) = n.children.each_slice(2).to_h.size
def index_to_h(n) = n.children.each_with_index.to_h { |k, i| [i, k.value] }
def cons_to_h(n) = n.children.each_cons(2).to_h { |k, v| [v.value, k.value] }
def set_size(n) = n.children.each_slice(2).to_set.size
def entries_of(n) = n.children.each_slice(2).each_entry.to_a
def entry_walk(n)
  seen = []
  n.children.each_slice(2).each_entry { |a| seen << a.size }
  seen
end
def zipped(n) = n.children.each_slice(2).zip([1, 2])
def uniq_by(n) = n.children.each_slice(2).uniq { |a| a.size }
def chunked(n) = n.children.each_slice(2).chunk_while { |a, b| a.size == b.size }.to_a
def windows(n) = n.children.each_slice(2).each_slice(2).to_a
def folded(n) = n.children.each_slice(2).inject([]) { |a, b| a + b }
def counted(n) = n.children.each_slice(2).count
def summed(n) = n.children.each_slice(2).sum(0) { |a| a.size }
def reversed(n) = n.children.each_slice(2).reverse_each.to_a
def each_to_h(n) = n.children.each.to_h { |k| [k.value, 1] }

b = Builder.new
b.nest
[:a, 1, :b, 2].each { |v| b.add(v) }
n = b.root.children.first
p vals(to_h_pairs(n))
p vals(to_h_block(n))
p vals(to_h_one(n))
p vals(to_h_size(n))
p vals(index_to_h(n))
p vals(cons_to_h(n))
p vals(set_size(n))
p vals(entries_of(n))
p vals(entry_walk(n))
p vals(zipped(n))
p vals(uniq_by(n))
p vals(chunked(n))
p vals(windows(n))
p vals(folded(n))
p vals(counted(n))
p vals(summed(n))
p vals(reversed(n))
p vals(each_to_h(n))
