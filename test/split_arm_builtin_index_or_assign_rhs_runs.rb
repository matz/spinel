class Notes
  def initialize; @v = {}; end
  def []=(k, v); @v[k] = v; end
  def [](k) = @v[k]
end
class Board
  def initialize; @n = Notes.new; end
  def now = @n
end
h = [Time, Board.new][ARGV.size]
begin
  h.now[:a] ||= (puts "rhs evaluated"; 1)
rescue NoMethodError => e
  puts e.message[0, 28]
end
