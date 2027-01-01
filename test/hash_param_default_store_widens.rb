# A Hash that is a parameter's default, kept in an instance variable, takes any key stored through the reader.
class ByKeyword
  attr_reader :items
  def initialize(items: {})
    @items = items
  end
end
k = ByKeyword.new
k.items["a"] = 1
k.items[:b] = "two"
p k.items, ByKeyword.new.items
h = { x: 1 }
ByKeyword.new(items: h).items["y"] = 2
p h

class ByMasgn
  attr_reader :kin, :word, :seen
  def initialize(kin = {}, word = false, seen: Hash.new(0)) = (@kin, @word, @seen = kin, word, seen)
end
m = ByMasgn.new
m.kin["a"] ||= ByMasgn.new({}, true)
m.seen["n"] += 2
m.seen[[1, 2]] += 3
p m.kin.keys, m.kin["a"].word, m.seen, m.seen["none"]

# through the super of a Struct's or a Data's own initialize
Node = Struct.new(:links, :word) do
  def initialize(links = {}, word = false) = super
end
root = Node.new
%w[ab ac].each { |w| w.each_char.reduce(root) { |n, c| n.links[c] ||= Node.new }.word = true }
p root.links.keys, root.links["a"].links.keys, root.links["a"].links["b"].word

Given = Struct.new(:opts) do
  def initialize(opts = {})
    super(opts)
  end
end
g = Given.new
g.opts["k"] = 1
p g

Named = Struct.new(:tags, :opts, keyword_init: true) do
  def initialize(tags: [], opts: {}) = super
end
n = Named.new
n.tags << :a
n.opts["k"] = 1
n.opts[:z] = nil
p n, Named.new(opts: { a: 1 }).opts

Item = Data.define(:meta) do
  def initialize(meta: {}) = super
end
i = Item.new
i.meta["k"] = 1
p i, i.with(meta: { q: 2 }).meta

# the store in a method of the Struct itself
Tally = Struct.new(:counts) do
  def initialize(counts = {})
    super(counts)
  end
  def add(k) = counts[k] = (counts[k] || 0) + 1
end
t = Tally.new
%w[a b a].each { |w| t.add(w) }
p t.counts, t.counts.sum { |_, v| v }

Bag = Struct.new(:held, :size) do
  def initialize(size) = super({}, size)
  def put(k, v) = held[k] = v
end
b = Bag.new(2)
b.put("a", 1)
b.put(:b, nil)
p b
