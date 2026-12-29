# A StringIO subclass with its own write, stored into $stdout: a bare puts
# or print goes through that write.
require "stringio"

class Cap < StringIO
  def write(*a) = super(*a.map { |x| x.to_s.upcase })
end
c = Cap.new
saved = $stdout
$stdout = c
puts "x", 1
print "y"
$stdout = saved
p c.string

# a write of two parameters takes puts' line and newline; print's one
# argument is CRuby's ArgumentError
class TwoReq < StringIO
  def write(a, b) = super("#{a}|#{b}")
end
t = TwoReq.new
t.puts "k"
begin
  t.print "j"
rescue ArgumentError => e
  p e.class
end
p t.string
