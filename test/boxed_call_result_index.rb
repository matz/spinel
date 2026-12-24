class Box
  def initialize(v) = @v = v
  def v = @v
end
o = Box.new(Object.new).v
begin
  p [10, 20, 30][o]
rescue TypeError => e
  puts e.message
end

other = Box.new(Object.new).v
begin
  p "abc"[other]
rescue TypeError => e
  puts e.message
end
valid = Box.new(1).v
p [10, 20, 30][valid]
