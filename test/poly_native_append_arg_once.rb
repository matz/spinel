require "strscan"
require "stringio"

def item
  puts "called"
  "v"
end

def outer(x)
  [x]
end

queue = %w[a b c]
list = [[], 1].first
list << [queue.shift]
p list
p queue

list << outer(item)
p list

sc = [StringScanner.new(+"ab"), 1].first
sc << item
p sc.string

io = [StringIO.new, 1].first
io << item
p io.string

s = [+"x", 1].first
s << item
p s

n = [5, 1].first
p(n << 2)
