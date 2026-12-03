# Data.define with a member name only the run time knows: refused at
# compile time, as Struct.new's is.
m = :x
m = nil if ARGV.size > 99
D = Data.define(:a, m)
p D.new(1, 2)
