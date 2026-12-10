# A program of the project. The interpreter of its executable runs it,
# and the file is in the executable. Count is native code, and Label is a
# file of the program that the interpreter runs.
require_relative "../lib/count"
require_relative "../lib/label"

COUNT = Count.new
ARGV.first.to_s.split.each { |word| COUNT.add(word) }
puts Label.of(COUNT.total)
p COUNT.top(n: 2)
p [$0, __FILE__ == $0, ARGV.size]
# Each other argument is a script of the machine. The executable reads it
# at each run.
ARGV.drop(1).each { |path| load path }
