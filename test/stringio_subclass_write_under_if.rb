# A StringIO subclass's write under a condition that does not hold leaves
# puts to StringIO's own write.
require "stringio"
class A < StringIO
  if ARGV.size > 3
    def write(s) = super(s.to_s.upcase)
  end
end
a = A.new
a.puts "x"
p a.string
