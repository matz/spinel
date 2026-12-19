# The loop over a table of tuples is left as written: the block reads an
# entry's Hash other than through a splat (`o[:seen] = true` changes the
# table's own Hash), which a copy per entry would not.
TABLE = [[:a, {x: 1}], [:b, {x: 2}]]

class C
  TABLE.each { |n, o| o[:seen] = true; attr_accessor n }
end

p C.instance_methods(false).sort, TABLE
