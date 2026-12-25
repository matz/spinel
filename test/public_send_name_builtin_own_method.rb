# A name the run gives reaches a builtin receiver's own methods, those that take any number of arguments too
class Writer
  def attach = (@io = $stdout)
  def put_line = @io.public_send([:puts, :itself][ARGV.size], "line")
end
w = Writer.new
w.attach
w.put_line
io = $stdout
p io.respond_to?(:puts)
io.public_send([:puts, :itself][ARGV.size], "a")
io.public_send([:print, :itself][ARGV.size], "b\n")
io.public_send([:write, :itself][ARGV.size], "c\n")
io.public_send([:printf, :itself][ARGV.size], "%d\n", 4)
io.public_send([:putc, :itself][ARGV.size], "e")
io.public_send([:p, :itself][ARGV.size], "e") rescue puts $!.message
1.public_send([:puts, :itself][ARGV.size], "e") rescue puts $!.message
x = [$stdout, 3][ARGV.size]
x.public_send([:puts, :itself][ARGV.size], "boxed")
$stdout.send([:puts, :itself][ARGV.size], "s")
m = "a-b".match(/(a)-(b)/)
p m.public_send([:values_at, :itself][ARGV.size], 1, 2)
R = Struct.new(:a, :b)
p R.new(1, 2).public_send([:values_at, :itself][ARGV.size], 1)
p [3, 1].public_send([:min, :itself][ARGV.size]), 5.public_send([:clamp, :itself][ARGV.size], 1, 3)
S = Struct.new(:a, :b)
D = Data.define(:x)
s = S.new(1, 2)
i = ARGV.size
p s.public_send([:members, :itself][i]), s.public_send([:values_at, :itself][i], 1), s.public_send([:size, :itself][i])
p s.public_send([:[], :itself][i], :a), s.public_send([:dig, :itself][i], :b), s.public_send([:to_h, :itself][i])
s.public_send([:[]=, :itself][i], :a, 9)
p s.public_send([:values, :itself][i]), s.public_send([:eql?, :itself][i], s), s.public_send([:deconstruct, :itself][i])
d = D.new(x: 3)
p d.public_send([:to_h, :itself][i]), d.public_send([:members, :itself][i]), d.public_send([:inspect, :itself][i])
class T < Struct.new(:q)
  def go(n) = send(n)
end
p T.new(4).go([:members, :itself][i])
