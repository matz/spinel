# Integer#digits with a base past the machine word, where the receiver or the
# base is known only at run time: a digit may be a Bignum itself.
def pick(i) = [12, 2**70, -7, 2**64, "s"][i]

p pick(0).digits(2**65)
p pick(1).digits(2**65)
p pick(3).digits(2**65)
p pick(1).digits(2**62), pick(1).digits(10).size

[10, 2**65, 2**66].each { |b| p pick(0).digits(b), pick(1).digits(b).size, 12.digits(b) }

p (2**70).send(:digits, 2**65), 12.send(:digits, 2**65)
p 12.method(:digits).call(2**65), (2**200).method(:digits).call(2**65).size

def failing
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
failing { pick(2).digits(2**65) }
failing { pick(2).digits(-(2**65)) }
failing { pick(0).digits(-(2**65)) }
failing { pick(1).digits(-(2**65)) }
failing { pick(0).digits([1, 2**65][0]) }
failing { pick(0).digits([3.7, 2**65][0]) }
failing { pick(0).digits([nil, 2**65][0]) }

# a class with a digits of its own
class Own
  def digits(*a) = [:own, a.size]
end

def dispatch(i, b)
  x = [12, 2**64, Own.new, -7][i]
  x.digits(b)
rescue => e
  e.class
end
4.times { |i| p dispatch(i, 2**65), dispatch(i, 16) }

def literal(i)
  x = [12, 2**64, Own.new, -7][i]
  x.digits(2**65)
rescue => e
  e.class
end
4.times { |i| p literal(i) }

d = pick(1).digits(2**65)
d.each { |x| p x + 1 }
p d.sum, d == [0, 32], d.map { |x| x * 2**65 }
big = (2**64).digits(2**65)
p big, big[0] == 2**64, big[0].class
