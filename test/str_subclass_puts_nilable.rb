# puts writes a String subclass instance's bytes where the value comes from an
# expression that may be nil
class Buf < String
  def to_s = "to_s"
end
b = Buf.new("pp")
def side(x) = (print "once "; x)
puts(ARGV.empty? ? b : nil)
puts(ARGV.empty? ? nil : b)
puts((ARGV.empty? ? b : nil), "c")
puts(ARGV.empty? ? side(b) : nil)
$stdout.puts(ARGV.empty? ? b : nil)
print((ARGV.empty? ? b : nil), "\n")
