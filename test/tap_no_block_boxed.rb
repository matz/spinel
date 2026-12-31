# tap with no block on a value only the run types: LocalJumpError from Kernel's, a program class's own where it has one.
class Own
  def tap(n = 1) = [:own, n]
end

class Asks
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(*) = true
end

def try
  p yield
rescue LocalJumpError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

def made(x)
  puts "made"
  x
end

def hand_on(k, &b) = k.tap(&b)

[Own.new, 3, "s", nil, [1], Asks.new].each { |x| try { x.tap } }
xs = [4, :five, Own.new]
try { made(xs[1]).tap }
try { hand_on(xs[0]) }
try { hand_on(xs[2]) }
try { hand_on(xs[0]) { |x| p x } }
none = ARGV.size > 5 ? xs[0] : nil
p none&.tap
