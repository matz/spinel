# Evaluate the qualifier once per arm, before asking for the shape.
class K
  def self.===(x)
    puts "match?"
    block_given? ? yield : $match
  end
  def deconstruct = (puts "array"; [1])
  def deconstruct_keys(keys) = (puts "hash"; { a: 2 })
end
$match = true
o = K.new
p(case o; in K[x] then x; else :no; end)
p(case o; in K(a:) then a; else :no; end)
$match = false
p(case o; in K[x] then x; else :no; end)
p(case o; in K(a:) then a; else :no; end)
