# a splat to a native class's method, on a receiver the program holds as any object
require 'stringio'

out = StringIO.new
[out, STDOUT].each do |io|
  a = [1, [2, 3], 'b']
  io.puts(*a)
  io.puts(:first, *a, 'last')
  io.puts(*[])
  io.print(*a, "\n")
  io.write(*a.map(&:to_s), "\n")
  io.printf(*["%s\n", 'f'])
end
n = [out, STDOUT].map { |io| io.write(*%w[ab c]) }
puts
p n
p out.string
