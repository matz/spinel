# Array#== asks an operand that is no Array for a public to_ary, calls its ==, and does not call to_ary
class Pub
  def to_ary = raise("to_ary called")
  def ==(o) = (puts "Pub#== called"; true)
end
class Priv
  def ==(o) = (puts "Priv#== called"; true)
  private def to_ary = [1]
end
class Args
  def to_ary(a, b) = [a, b]
  def ==(o) = :yes
end
class Missing
  def respond_to_missing?(n, all = false) = n == :to_ary || super
  def ==(o) = (puts "Missing#== called"; true)
end
class Plain
  def ==(o) = true
end

[Pub.new, Priv.new, Args.new, Missing.new, Plain.new].each do |o|
  p [1] == o, [1] != o
  p [[1]] == [o], [[1], 2].include?(o), [[1]].index(o)
  p({ a: [1] } == { a: o })
end
