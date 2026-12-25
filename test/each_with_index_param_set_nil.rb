# The index parameter of each_with_index on an Enumerator, set to nil in the
# block (on a branch that runs or one that never does), is held as an
# Integer or nil.
acc = []
p(5.downto(3).each_with_index { |x, i| i = nil if false; acc << [x, i] })
p acc
acc = []
5.downto(3).each_with_index { |x, i| i = nil if x == 4; acc << [x, i] }
p acc
