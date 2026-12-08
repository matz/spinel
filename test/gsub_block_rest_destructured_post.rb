# A destructured parameter of a gsub or sub block takes the match, so a rest
# parameter beside it is empty.
p "a".gsub(/a/) { |*r, (x, y)| r.inspect }
p "ab".gsub(/[ab]/) { |*r, (x, y)| r.size.to_s }
p "a".sub(/a/) { |*r, (x, y)| r.inspect }
p "a".gsub("a") { |*r, (x, y)| r.inspect }
p "a".gsub(/a/) { |(x, y), *r| r.inspect }
p "a".gsub(/a/) { |(x, y), *r| x }
p "a".gsub(/a/) { |*r| r.inspect }
p "a".gsub(/a/) { |*r, z| r.inspect }
