class Q < Range
  def to_s = "Q(#{super})"
  def inspect = "#<Q #{super}>"
end
q = Q.new(1, 3)
b = [q, 1][0]
puts b
puts [q, 2]
p b, [q]
puts "#{b}", b.to_s, b.inspect
puts q, q.to_s
p q
