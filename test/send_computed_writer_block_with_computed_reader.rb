# An attr writer reached by a computed send with a block takes no block, also in a program
# that reads the attribute by a computed send too (which makes the accessor a method).
class Plain
  attr_accessor :color, :size
end
class Other
end
t = [Plain.new, Other.new][ARGV.size]
s = %w[color x][ARGV.size]
t.public_send("#{s}=", 4) { 3 }
p t.public_send(s)
t.send("size=", 7) { 1 }
p t.send(%w[size x][ARGV.size])
u = Plain.new
u.__send__("#{s}=", :blue) { :red }
p u.public_send(s)
