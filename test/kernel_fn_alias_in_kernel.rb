# The alias in module Kernel, the method in Kernel after it
module Kernel
  alias old puts
  def puts(*a) = old("own", *a)
end
puts "x"
class Q
  def go = puts("q")
end
Q.new.go
Kernel.puts "k"
$stdout.puts "io"
