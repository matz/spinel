class Integer
  def pair(a, b) = [self, a, b]
  def twice(k = 0) = self * 2 + k
end

def spread(x, *a) = x.twice(*a)
def lead(x, *a) = x.twice(3, *a)
[1, 2**70].each do |x|
  p spread(x), spread(x, 2), lead(x)
  spread(x, 1, 2)
rescue ArgumentError => e
  puts e.message
end

def counted(a, log)
  log << :args
  a
end

log = []
[2**70, 3].each { |x| p x.twice(*counted([2], log)) }
p log

def spread_pair(x, *a) = x.pair(*a)
[1, 2**70].each do |x|
  a = 1
  p x.pair(a, *(a = 2; [a]))
  p spread_pair(x, :x, :y)
  spread_pair(x)
rescue ArgumentError => e
  puts e.message
end
