a = [1, 2, 3]
def a.size = raise("unexpected size")
def a.length = raise("unexpected length")
def a.each = raise("unexpected each")

result = a.each_index do |i|
  p i
  a << 4 if i == 1
end
p result.equal?(a)
p a.each_index { |i| break :done if i == 2 }
a.each_index { |i| p i; a.pop }
p a
p [].each_index { raise }
begin
  a.each_index(1) { }
rescue ArgumentError => e
  p e.message
end
