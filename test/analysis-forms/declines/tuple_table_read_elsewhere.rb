# The loop over a table of tuples is left as written: the constant is read
# elsewhere too, where a change of an entry (`TABLE[0][0] = :z`) would be
# missed by a copy per entry.
TABLE = [[:a, 1], [:b, 2]]
TABLE[0][0] = :z

class C
  TABLE.each { |n, v| attr_accessor n }
end

p C.instance_methods(false).sort
