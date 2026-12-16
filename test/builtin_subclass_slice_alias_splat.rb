class D < Array
  alias sl slice
  def mid(*a) = sl(*a)
end
class E < String; alias sl slice; end
class H < Hash; alias sl slice; end
d = D.new([1, 2, 3, 4])
e = E.new("hello")
h = H[a: 1, b: 2, c: 3]
args = ARGV.empty? ? [1, 2] : [0]
p d.sl(*args)
p e.sl(*args)
p h.sl(*[:a, :c])
one = [1]
p d.sl(*one)
p e.sl(*one)
p d.mid(*args)
p d.mid(2)
[[], [0, 1, 2]].each do |a|
  begin
    p d.sl(*a)
  rescue ArgumentError => x
    puts x.message
  end
  begin
    p e.sl(*a)
  rescue ArgumentError => x
    puts x.message
  end
end
[d, e].each { |o| p o.sl(*args) }
