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
