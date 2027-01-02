# String#unpack with a block on a boxed receiver in a program whose class has
# an unpack of its own: a String gives its values to the block and answers
# nil, the object runs its own method with the block, and `break v` answers v.
class Packet
  def unpack(f) = block_given? ? [f, yield(1)] : f
end

def pick(*list) = list[ARGV.size]

def go(r) = r.unpack("C*") { |x| p x; x.to_i + 1 }
p go("ab")
p go(Packet.new)

def pass(r, &b) = r.unpack("C*", &b)
p pass("ab") { |x| p [:pass, x] }
p pass(Packet.new) { |x| [:pass, x] }
p pass("ab")
p pass(Packet.new)

[Packet.new, "xyz", nil].each { |r| p(r&.unpack("a1") { |v| p v }) }

r = pick("abc", Packet.new)
p(r.is_a?(String) ? r.unpack("C*") { |x| p x } : r.unpack("C*") { |x| x })
pr = ->(x) { p [:lambda, x] }
p r.unpack("C2", &pr)
p r.unpack("C2", &nil)
p(r.unpack("C*") { |x| next if x < 99; p x })
p(r.unpack("C*") { |x| break x if x > 97 })
p(r.unpack("C*") { |x| break })
p "abc".unpack("a1C*") { |x| break [x] }
p "abc".unpack("C*", offset: 1) { |x| break x }
p(r.unpack("C*", offset: 1) { |x| p x })

def first_over(r, n)
  r.unpack("C*") { |x| return x if x > n }
  :none
end
p first_over(r, 97), first_over("", 1)

# the receiver runs once, ahead of the arguments
def recv(v) = (print "recv "; v)
def fmt = (print "fmt "; "C")
p(recv(pick("z", Packet.new)).unpack(fmt) { |x| p x })
p(recv(pick(Packet.new, "z")).unpack(fmt) { |x| x })

begin
  pick(5, "a").unpack("C") { |x| p x }
rescue NoMethodError => e
  puts e.message
end
