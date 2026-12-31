s = [+"ab",1][ARGV.size]
a = [[1],:x][ARGV.size]
begin
  p s.slice!(a,[7]) { 1 }
rescue => e
  p e.class
end
s = [+"abc", 1][ARGV.size]
i = [1, :x][ARGV.size]
p s.slice!(i, (puts "length"; 1.5))
p s
