# pop and shift on a frozen empty typed Array held in a local that may hold
# a String: FrozenError, as on a non-empty one; nil on an unfrozen empty one.
[[1.5], [1], ["s"], [:sym]].each do |src|
  a = src.dup
  a.pop
  a.freeze
  x = a
  x = "s" if ARGV.size > 99
  begin
    x.pop
    puts "no raise"
  rescue FrozenError => e
    puts e.message
  end
  begin
    x.shift
    puts "no raise"
  rescue FrozenError => e
    puts e.message
  end
end
b = [2.5]
b.pop
y = b
y = "s" if ARGV.size > 99
p y.pop
p y.shift
c = [1, 2].freeze
z = c
z = "s" if ARGV.size > 99
begin
  z.pop
rescue FrozenError => e
  puts e.message
end
d = [3]
w = d
w = "s" if ARGV.size > 99
p w.pop
p w.shift
p d
