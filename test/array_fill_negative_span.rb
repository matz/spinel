p [1, 2].fill(3, 5, -1)
p [1, 2].fill(5, -1) { raise "no yield" }
p [1, 2].fill(3, 5, 0)
p [1, 2].fill(5, 0) { raise "no yield" }
begin
  [1].fill((puts "value"; 2), "bad", (puts "length"; 3))
rescue TypeError => e
  p e.message
end

a = [1, 2].freeze
begin
  a.fill(5, -1) { 0 }
rescue FrozenError
  p :frozen
end
b = [1, 2]
p b.fill(9, (b << 3; 0))
c = [1, 2]
p c.fill(5, 0, 0)
p c.fill(5, 5, 0)
c = "after"
p c

begin
  [1, 2].fill(5, "a".."b")
rescue TypeError => e
  p e.message
end

a = [1, 2, 3]
p a.fill { |i| a.clear if i == 1; 8 }
b = [1, 2, 3]
p b.fill { |i| b.clear if i == 1; i }
b = "after"
p b
