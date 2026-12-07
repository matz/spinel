# A comparator block whose `next` gives a value of another kind than its
# Integer tail: the answer is read as the boxed value it is.
p [2.5, 1.5].min { |x| (next [nil]) if ARGV.size > 99; -1 }
p [2.5, 1.5].max { |x| (next [nil]) if ARGV.size > 99; -1 }
p [3, 1, 2].sort { |a, b| (next "s") if ARGV.size > 99; a <=> b }
p [3, 1, 2].min { |a, b| (next "s") if ARGV.size > 99; b <=> a }
# a `next` that runs, with a Float: counted by its sign
p [3, 1, 2].sort { |a, b| next 0.5 if a == 99; next -2.5 if a < b; a <=> b }
p [3, 1, 2].max { |a, b| next 1.5 if a > b; a <=> b }
