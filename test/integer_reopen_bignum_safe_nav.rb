class Integer
  def twice(k = 0) = self * 2 + k
end

def safe(x) = x&.twice(4)

p [1, nil, 2**70].map { |x| safe(x) }

calls = 0
[2**70, nil, 5, -(2**70)].each do |x|
  p x&.twice(calls += 1)
end
p calls
