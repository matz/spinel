# SizedQueue#max= on a boxed SizedQueue beside a program class with its own
# `def max=`: each value in the slot runs its own writer.
class Limit
  def max=(v)
    @max = v * 10
  end

  def max = @max
end

vals = [SizedQueue.new(2), Limit.new, Queue.new]
vals[0].max = 5
vals[1].max = 7
p vals[0].max, vals[1].max
p vals[0].send(:max=, 6), vals[0].max
r = (vals[0].max = 4)
p r, vals[0].max
begin
  vals[2].max = 3
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
begin
  vals[0].max = "x"
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
