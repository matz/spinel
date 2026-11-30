# SizedQueue#max= on a boxed SizedQueue beside a program class with
# `attr_accessor :max`: each value in the slot runs its own writer.
class Limit
  attr_accessor :max
end

lim = Limit.new
vals = [SizedQueue.new(2), lim, Queue.new]
vals[0].max = 5
vals[1].max = 7
p vals[0].max, vals[1].max
p(vals[0].max = 6)
p vals[0].max
begin
  vals[2].max = 3
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
  p [e.receiver.equal?(vals[2]), e.args]
end
begin
  vals[0].max = -1
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
p vals[0].max
