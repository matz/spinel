# Array() ahead of a later to_a stays a call where the program has its own Array, or the code runs later.
class O; end
class B
  def self.Array(x) = :own
end
class K < B
  p Array(O.new)
end
module E
  def Array(x) = :ext
end
module M
  extend E
  p Array(O.new)
end
END { p Array(O.new).size }
at_exit { p Array(O.new).size }
h = Hash.new { Array(O.new).size }
e = [1].lazy.map { Array(O.new).size }
S = Struct.new(:x)
class O; def to_a = [7, 8]; end
p h[1], e.first
