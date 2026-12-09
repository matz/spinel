# Constants a multiple assignment takes out of an Array of Strings
A, B = "a b".split
p A, B

# the constant is the Array's own element
SRC = %w[x y z].map(&:upcase)
C, D = SRC
C << "!"
p C, D, SRC, C.equal?(SRC[0])

# past the end is nil
E1, E2, E3 = "e f".split
p E1, E2, E3

F, *G, H = "f g h i".split
p F, G, H

module M; end
M::I, M::J = "i j".split
p M::I, M::J

class K
  L, N = "l n".split
  def both = L + N
end
p K.new.both, K::L.frozen?

def late = [P, Q]
begin
  late
rescue NameError => e
  puts e.message
end
P, Q = "p q".split
p late
