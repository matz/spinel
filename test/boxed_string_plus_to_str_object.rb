# String#+ on a boxed String converts an object of the program by its
# to_str.
class K
  def to_str = "k"
end
class Bad
  def to_str = 5
end
class None; end
s = [+"x", 1][0]
p s + K.new
t = [+"y", 2][0]
t += K.new
p t
p [s, 1][0] + [K.new, 1][0]
begin
  s + Bad.new
rescue TypeError => e
  p e.message
end
begin
  s + None.new
rescue TypeError => e
  p e.message
end
p (s + K.new).frozen?
