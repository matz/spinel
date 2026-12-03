# Array#fill with a block on an Array held in a value of more than one
# kind stores each value as the block answers it: a block that raises
# part way leaves the elements before it filled, as CRuby's fill does.

def id(v) = v
id("x") if ARGV.size > 99

a = [1, 2, 3, 4]
begin
  id(a).fill { |i| raise "x" if i == 2; -i - 1 }
rescue
end
p a

b = [1, 2, 3, 4]
c = b
c = nil if ARGV.size > 99
begin
  c.fill { |i| raise "y" if i == 3; i * 10 }
rescue => e
  p e.message
end
p b

f = [1.5, 2.5, 3.5]
begin
  id(f).fill(1) { |i| raise "z" if i == 2; i * 0.5 }
rescue
end
p f

s = %w[a b c d]
begin
  id(s).fill(1, 2) { |i| raise "w" if i == 2; "v#{i}" }
rescue
end
p s

m = [1, "two", :three, 4]
begin
  id(m).fill(0..2) { |i| raise "q" if i == 1; [i] }
rescue
end
p m

n = [5, 6, 7]
p id(n).fill { |i| i + 100 }
p n
p id([1, 2, 3]).fill(-2) { |i| i * i }
