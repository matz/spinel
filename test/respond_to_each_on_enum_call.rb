# A respond_to?(:each) on the value of an Enumerable builtin call (tally,
# group_by, min_by) leaves that call its own definition
p [1, 2].tally.respond_to?(:each)
p [1, 2, 2].tally.respond_to?(:each, true)
p [1, 2, 3].group_by(&:odd?).respond_to?(:each)
p %w[a bb].min_by(&:size).respond_to?(:each)
p [1, 2].tally
