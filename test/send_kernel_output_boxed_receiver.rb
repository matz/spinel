# A Kernel output function sent to a boxed receiver: IO's method where the
# value is an IO, Kernel's function for every other value. The receiver
# runs first, then the arguments, each once.
def r(v)
  puts "recv #{v.class}"
  v
end

def a(v)
  puts "arg #{v.inspect}"
  v
end

p [5, :x][0].send(:puts, 1)
p [:x, 5][0].send(:print, "a", "b\n")
[nil, 5][0].send(:printf, "%05d\n", 42)
p ["s", 5][0].send(:putc, "z")
puts
p r([5, $stdout][0]).send(:puts, a(1), a([2, [3]]))
p r([$stdout, 5][0]).send(:puts, a(4))
p r([$stdout, 5][0]).send(:putc, 65)
puts
r([$stdout, 5][0]).send(:printf, "%s-%s\n", a(:p), a(:q))
r([5.5, $stdout][0]).send(:print, a("x"), a("y"), "\n")

path = "/tmp/send_kernel_output_boxed_receiver_#{Process.pid}.txt"
File.open(path, "w") do |f|
  [f, 1].each { |v| v.send(:puts, "line #{v.class}") }
  [1, f].each { |v| v.send(:print, "print #{v.class}\n") }
end
print File.read(path)
File.delete(path)
p $stdout.putc(65)
p 5.send(:putc, 66)
p [$stdout, 1][0].putc(67)
x = [$stdout, 1][0]
p x.putc("D")
p [5, :x][1].send(:p, 7, 8)
x = [5, $stdout][0]
x.send(:puts, "local")
# a boxed IO's putc with no argument or two: the arity error, the arguments run first
def putc_count(x)
  x.putc(a(1), a(2))
rescue ArgumentError => e
  puts e.message
end
putc_count([$stdout, 1][0])
begin
  [$stdout, 1][0].putc
rescue ArgumentError => e
  puts e.message
end
