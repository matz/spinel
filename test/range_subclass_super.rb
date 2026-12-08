class Q < Range
  def to_s = "Q(#{super})"
  def first(n = 1) = super(n).map { |v| v * 2 }
  def size = super + 100
end
q = Q.new(2, 4)
puts q.to_s
p q.first(2), q.size
p q
puts "#{q}"
