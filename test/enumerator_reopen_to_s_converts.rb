# Interpolation and the writers convert an Enumerator by the program's to_s.
class Enumerator
  def to_s = "my to_s"
end
a = 1.step(10, 3)
e = [1, 2].each
p "#{a}", "#{e}", "#{(1..9).step(3)}", "#{1.0.step(2.0, 0.5)}"
puts e, a
print e, "\n"
$stdout.puts e
$stdout << a << "\n"
$stdout.write(e, "\n")
p a.to_s, e.to_s, a.inspect.start_with?("("), e.inspect.start_with?("#<")
def make = [3].each
p "#{make}"
p "#{[e]}".start_with?("[#<")
x = nil
x = [1].each if ARGV.size > 0
p "#{x}"
puts x
y = [[1].each][3]
p "#{y}"
