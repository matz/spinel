# puts of a splat beside a ** while the program assigns $stdout: an empty ** passes no argument
require 'stringio'
def say(a, h) = puts(*a, **h)
$stdout = StringIO.new
say([1], {})
STDOUT.puts $stdout.string
say([1, 2], { a: 3 })
STDOUT.puts $stdout.string
