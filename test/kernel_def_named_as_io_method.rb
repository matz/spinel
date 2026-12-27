# IO has a public puts, print, putc, printf and gets, and Kernel private ones.
# A def of the name in a body of Kernel or Object is a public method of every
# value but an IO, a value of no known class included.
module Kernel
  def puts(*a) = $stdout.write("own puts ", a.size, "\n")
  def printf(*a) = $stdout.write("own printf ", a.size, "\n")
  def gets(*a) = "own gets"
end
class Object
  def print(*a) = $stdout.write("own print ", a.size, "\n")
  def putc(a) = $stdout.write("own putc\n")
end
class A; end

[5, "s", A.new, nil, $stdout].each do |v|
  v.puts(1)
  v.print("x\n")
  v.putc("x")
  v.printf("%d\n", 3)
end
[5, :b].each { |v| p v.gets }
