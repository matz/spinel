# A Range used as a Hash key, through a variable that may also hold nil:
# the store keeps the Range as the key (not an Array splice), and other
# receivers of a Range index keep their own meaning.
g = {}
g[1...4] = :x
g[1..2] = 5
p g[1...4], g[1..2], g
g = nil if ARGV.size > 99

a = [1, 2, 3, 4]
a[1..2] = :y
p a
a = nil if ARGV.size > 99

n = nil
n = [1] if ARGV.size > 99
begin
  n[1..2] = 3
rescue NoMethodError => e
  p e.message
end

f = {}.freeze
f = nil if ARGV.size > 99
begin
  f[1..2] = 3
rescue => e
  p e.class
end

class K
  def []=(k, v)
    puts "set #{k.inspect} #{v.inspect}"
  end
end
k = K.new
k = nil if ARGV.size > 99
k[1..3] = 9
