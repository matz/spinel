# A reopened Object#inspect and Object#to_s do not reach a subclass of Array, Hash or String: the builtin's
# own inspect and to_s come first in its lookup.
class Object
  def inspect = "ROOT"
  def to_s = "ROOTS"
end
class A < Array; end
class H < Hash; end
class S < String; end
class E < StandardError; end
class Plain; end
p [A.new([1])]
p A.new([1])
p H[1, 2]
p [H[3, 4]]
p [S.new("s")]
p S.new("t")
puts "#{A.new([1])}"
puts A.new([2]).to_s
puts "#{S.new("q")}"
p E.new("m")
p Plain.new
puts Plain.new
# puts of a value typed as one of these classes
class KE < KeyError; end
puts E.new("e1")
puts KE.new("k1")
$stdout.puts E.new("e2")
puts A.new([5, 6])
puts H[7, 8]
puts S.new("s2")
