# A reopened Range#each that yields several values at once: min_by, group_by
# and their kin take them as one element.
class Range
  def each
    print "<1>"
    yield 3, 4
    print "<2>"
    yield 1, 2
    self
  end
end

r = (1..2)
p r.group_by { |a, b| b }
p r.min_by { |a, b| b }
p r.max_by(1) { |a, b| b }
p r.minmax_by { |a, b| b }
p r.inject { |a, b| a + b }
p r.partition { |a, b| b == 2 }
p r.each_with_object([]) { |x, o| o << x }
last = proc { |a, b| b }
p r.group_by(&last)
