# A splat call of a Ruby-side def on a native class (StringIO#printf): the
# def takes the splat as any method does (it was refused: "no binding takes
# the gathered arguments").
require 'stringio'
def fmt(format, *args)
  io = StringIO.new(+"")
  io.printf(format, *args)
  io.string
end
p fmt("%d-%s", 3, "x")
p fmt("%05.1f", 2.25)
p fmt("plain")
l = -> format, *args { io = StringIO.new(+""); io.printf(format, *args); io.string }
p l.call("%d", "0b1010")
p l.call("%x|%o", 255, 8)
