# A StringIO is Enumerable over its lines: a Set is built from them, and
# the boxed value answers is_a?(Enumerable) as CRuby's does.
require "stringio"
require "set"
p StringIO.new(+"a\nb\n").to_set
p Set.new(StringIO.new(+"b\na\nb\n"))
p Set.new(StringIO.new(+"x\ny\n")) { |l| l.chomp }
x = [StringIO.new(+"a\n"), 1][ARGV.size]
p x.is_a?(Enumerable)
p StringIO.new(+"q").is_a?(Enumerable)
