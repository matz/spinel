# The loop is left as written: the table's entries have different lengths,
# so a variable is nil for some entries and drops a place of others.
class C
  [[:a, 1], [:b, 2, 3], [:c]].each { |n, v| attr_reader n }
end

p C.instance_methods(false).sort
