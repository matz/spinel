class Object
  def bytes(a, b) = "#{a}:#{b}"
end
n = [Random.new(1), nil][1]
p n.bytes(3, 4) { }
p n.bytes(5, 6) { |x| break x }
[nil, 4, :a, 2.5].each { |v| p(v.bytes(1, 2) { 7 }) }
begin
  ["ab", nil][0].bytes(1, 2) { 7 }
rescue ArgumentError => e
  puts e.message
end
class Object
  def chars(a) = "#{a}!"
end
[nil, 4, :a].each { |v| p v.chars(3) { |x| x } }
