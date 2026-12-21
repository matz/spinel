# A Method captured on a block parameter that the block may also write a
# value of another class into binds whichever value the parameter holds.

p [1].map { |v| v = "a" if ARGV.size == 99; v.method(:frozen?).call }
p [1, 2].map { |v| v = "a" if ARGV.size == 99; v.method(:to_s).call }
p [3].map { |v| v = "a" if ARGV.empty?; v.method(:size).call }
p [4.5].map { |v| v = :s if ARGV.size == 99; v.method(:inspect).call }
p %w[x y].map { |v| v = 7 if v == "y"; v.method(:succ).call }

def m(x)
  x = [x] if ARGV.size == 99
  x.method(:to_s).call
end
p m(5)
