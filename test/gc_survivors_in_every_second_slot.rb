# Survivors in every second slot of an allocator chunk: each free slot
# between two of them is a run of its own. What is kept and what is made in
# the holes, with a finalizer or without, holds its own bytes.
class Node
  attr_reader :name, :nums
  def initialize(i)
    @name = "node #{i}"
    @nums = [i, i + 1]
  end
end

def kept(count)
  strs = []
  hashes = []
  nodes = []
  arrays = []
  count.times do |i|
    s = "/posts/#{i}"
    h = { "id" => s }
    n = Node.new(i)
    a = Array.new(20) { |k| i + k }
    a << i
    next if i.odd?
    strs << s
    hashes << h
    nodes << n
    arrays << a
  end
  [strs, hashes, nodes, arrays]
end

def whole?(all)
  strs, hashes, nodes, arrays = all
  strs.each_with_index.all? { |s, k| s == "/posts/#{k * 2}" } &&
    hashes.each_with_index.all? { |h, k| h.size == 1 && h["id"] == "/posts/#{k * 2}" } &&
    nodes.each_with_index.all? { |n, k| n.name == "node #{k * 2}" && n.nums == [k * 2, k * 2 + 1] } &&
    arrays.each_with_index.all? { |a, k| a.size == 21 && a[19] == k * 2 + 19 && a[20] == k * 2 }
end

def churn(turns)
  total = 0
  turns.times do |i|
    text = "/posts/#{i}"
    found = {}
    found["id"] = text
    n = Node.new(i)
    a = Array.new(20, i)
    a << 1
    total += found.size + n.nums[1] - i + a.size - 21
    total -= 100 unless found["id"] == "/posts/#{i}" && n.name == "node #{i}" && a[0] == i
  end
  total
end

all = kept(600)
p churn(3000), whole?(all)
GC.start
p churn(3000), whole?(all)
# the holes again, after half of the survivors are gone
all[0].each_index { |k| all[0][k] = "/posts/#{k * 2}" if k.odd? }
GC.start
p churn(3000), whole?(all)

ts = 4.times.map { |t| Thread.new { mine = kept(200); [churn(1000), whole?(mine)] } }
p ts.map(&:value)
