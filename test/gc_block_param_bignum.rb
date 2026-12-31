# A block parameter that holds a big Integer, handed a small one: the Integer
# made for it lives through the collections the block's own allocations run.
keep = proc { |n| t = Array.new(200) { |k| "y#{k}" }; [n, t.size, n + 1] }
p keep.call(2**70), keep.call(ARGV.size + 4)
bad = 0
200.times do |i|
  got = keep.call(i)
  bad += 1 unless got[0] == i && got[2] == i + 1
end
p bad

class Integer
  def halved(depth, &blk)
    return blk.call(self) if depth == 0
    (self / 2).halved(depth - 1, &blk)
  end
end
def out(n) = n.halved(1) { |v| return [Array.new(200) { |k| "z#{k}" }.size, v] }
p out(2**70), out(3)
200.times { |i| bad += 1 unless out(i)[1] == i / 2 }
p bad
