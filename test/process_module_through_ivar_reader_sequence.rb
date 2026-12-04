# Process's class methods on an instance variable, a reader or a sequence
# that holds Process beside a value of another kind.
@m = [1, Process][1]
p @m.pid > 0
p @m.ppid > 0
begin
  @m.kill
rescue ArgumentError => e
  p e.message
end
begin
  @m.kill(:TERM)
rescue ArgumentError => e
  p e.message
end
p @m.clock_gettime(Process::CLOCK_MONOTONIC).is_a?(Float)

@n = [Thread.new { sleep }, Process][1]
p @n.pid > 0

class Box
  def initialize(v) = @v = v
  attr_reader :v
end
begin
  Box.new([Thread.new { sleep }, Process][1]).v.kill
rescue ArgumentError => e
  p e.message
end
m = [Thread.new { sleep }, Process][1]
begin
  (nil; m).kill
rescue ArgumentError => e
  p e.message
end
def side = (puts "side"; 1)
p (side; m).pid > 0
x = [Process, 2]
p x.map { |v| v == Process ? v.pid > 0 : v }
