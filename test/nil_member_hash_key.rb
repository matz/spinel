# A member or an attribute the program sets to nil is a key among Strings and Integers.
Emp = Struct.new(:name, :boss)
staff = [Emp.new("ann", nil), Emp.new("bob", "ann"), Emp.new("cat", "ann"), Emp.new("dan")]
tree = staff.group_by(&:boss)
walk = lambda do |boss, depth|
  (tree[boss] || []).each do |e|
    puts "  " * depth + e.name
    walk.(e.name, depth + 1)
  end
end
walk.(nil, 0)
p tree.keys, tree[nil].size

count = Hash.new(0)
staff.each { |e| count[e.boss] += 1 }
p count, count[nil]

Opt = Struct.new(:key, :size, keyword_init: true)
sizes = {}
[Opt.new(key: "a", size: 1), Opt.new(size: 2)].each { |o| sizes[o.key] = o.size }
p sizes

Pos = Data.define(:line)
p [Pos.new(3), Pos.new(nil), Pos.new(3)].group_by(&:line).transform_values(&:size)

Tag = Struct.new(:text) do
  def initialize(text, keep) = super(keep ? text : nil)
end
seen = {}
[Tag.new("x", true), Tag.new("y", false)].each { |t| seen[t.text] = true }
p seen

class Item
  attr_accessor :data
  def initialize = @data = "new"
end
a = Item.new
b = Item.new
b.data = nil
by = {}
[a, b].each { |i| (by[i.data] ||= []) << i }
p by.keys, by[nil] == [b]

# none is nil here
Word = Struct.new(:text)
p [Word.new("p"), Word.new("q")].group_by(&:text).keys.map(&:upcase)
