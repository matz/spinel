# Keywords passed to a builtin's Method object, or to a send whose name the
# run computes, reach the method as keywords, not as a positional Hash.
p "a\nb\n".method(:lines).call(chomp: true)
p 2.5.method(:round).call(half: :even)
p 25.5.method(:round).call(0, half: :even)
p "AB".method(:unpack1).call("C", offset: 1)
p "abc".method(:encode).call("UTF-8", invalid: :replace)
p 1.method(:step).call(by: 3, to: 10).to_a
m = "a\nb\n".method(:lines)
p m.(chomp: true)
p m[chomp: true]
p m.to_proc.call(chomp: true)
p m.call
p m.call(",")

class String
  def kws(*a, **k) = [self, a, k]
end
p "s".method(:kws).call(1, y: 2)
p "s".method(:kws).call(3)
def id(x) = x
p id("t".method(:kws)).call(4, z: 5)

n = "round".dup
p 25.send(n, -1, half: :even)
p 25.public_send(n, -1, half: :up)
p 25.5.send(n, 0, half: :even)
p 2.5.send(n, half: :even)
p((25.clamp(-1, half: :even) rescue $!.message))
p((25.between?(-1, half: :even) rescue $!.message))
