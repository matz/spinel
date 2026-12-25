# The nil of `c ? nil : []` stays nil for each use of it: no use takes it for an
# empty Array or Hash.
def list(c) = c ? nil : []
def hash(c) = c ? nil : {}
def early(c)
  return nil if c
  []
end
def modifier(c) = ((raise "x" unless c) rescue [])

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError
  puts "#{label}: NoMethodError"
end

[true, false].each do |c|
  v = list(c)
  p v == [], v != [], v === [], [] == v, v.nil?, v.frozen?
  puts "if" if v == []
  puts v
  p v & [1], v | [1], [*v], Array(v)
  try("each_with_index") { v.each_with_index.to_a }
  try("cycle") { v.cycle(1).to_a }
  try("lazy") { v.lazy.map { |x| x }.to_a }
  try("each_cons") { v.each_cons(2).to_a }
  try("minus") { v - [1] }
  try("times") { v * 2 }
  try("size") { v.size }
  try("to_a") { v.to_a }

  h = hash(c)
  p h == {}, h.nil?, h.frozen?, h.to_h, h.to_a
  try("key?") { h.key?(:a) }
  try("map") { h.map { |k, x| [k, x] } }

  p early(c) == [], modifier(c) == []
end
