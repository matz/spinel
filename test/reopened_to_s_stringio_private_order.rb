# StringIO converts a value by its to_s when it writes it, after all the
# arguments are evaluated, and a private reopened to_s still answers.
class Integer
  def to_s(*) = $pre ? "P" : "I"
  private :to_s
end
require "stringio"
$pre = true
s = StringIO.new
s.print(1, ($pre = false; 2))
s.puts 3
s << 4
s.write(5, 6)
p s.string
