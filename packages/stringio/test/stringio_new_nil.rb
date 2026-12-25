# StringIO.new(nil) makes a StringIO that holds no String, as CRuby's:
# #string and #read answer nil, a write writes nothing, its size is 0, and
# #string= gives it one. A String that may be nil, or a nil a subclass
# hands its super, does the same.
require 'stringio'
io = StringIO.new(nil)
p io.string
p io.read
p io.write("a")
p io.size
p io.eof?
p io.gets
s = io.string
puts(s ? "a String" : "no String")
begin
  s.size
rescue NoMethodError => e
  puts "NoMethodError: #{e.message[/undefined method '\w+' for nil/]}"
end
io.string = +"now"
p io.read
h = { a: +"x" }
p StringIO.new(h[:b]).string
p StringIO.new(h[:a]).string
class HoldsNone < StringIO
  def initialize(s) = super(s)
end
p HoldsNone.new(nil).read
# A real string still constructs normally.
io = StringIO.new("ok")
puts io.string
