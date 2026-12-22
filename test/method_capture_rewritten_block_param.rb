# A Method captured on a block parameter the block may rewrite with
# another type: it binds whatever value the parameter holds.
p [1].map { |v| v = "a" if ARGV.size == 99; v.method(:frozen?).call }
p [2, 3].map { |v| v = "x" if ARGV.size == 99; v.method(:to_s).call }
p %w[ab cd].map { |s| s = 5 if ARGV.size == 99; s.method(:upcase).call }
p [4].map { |v| v = "a" unless ARGV.size == 99; v.method(:upcase).call }
