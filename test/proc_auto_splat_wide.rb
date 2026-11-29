spread = proc { |a, b, *rest| "#{a} #{b} #{rest.size} #{rest.last}" }
puts spread.call((1..18).to_a)
puts spread.call((1..70).to_a)
puts spread.call((1..16).to_a)
two = proc { |a, b| "#{a}-#{b}" }
puts two.call((1..20).to_a)
opt = proc { |a, b = :d, *r, z| "#{a} #{b} #{r.size} #{z}" }
puts opt.call((1..30).to_a)
words = proc { |x, *ys| ys.map(&:upcase).join(",") }
puts words.call(%w[a b c d e f g h i j k l m n o p q r s t])
def each_row
  yield (1..20).to_a
end
each_row { |a, *r| puts "#{a} #{r.size}" }
