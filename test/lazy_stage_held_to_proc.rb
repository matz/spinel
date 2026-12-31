# an object's to_proc runs once, as the stage is called
class Double
  def to_proc = (puts "to_proc"; proc { |x| x * 2 })
end
[Double.new, :succ].each do |d|
  h = d
  t = [1, 2].lazy.map(&h)
  puts "built"
  p t.to_a, t.to_a
end

# also held under a name, for a chain forced in place or later
h = [Double.new, 1][0]
l = [1, 2].lazy.map(&h)
puts "held"
p l.to_a, l.first(1)
p [3, 4].lazy.map(&h).first(1)
def run(f) = [5].lazy.map(&f).to_a
p run(h), run(:succ), run(proc { |v| v * 7 })
