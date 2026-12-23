# puts and print of a call no method answers raise NoMethodError at run
# time, as CRuby does, where the value would be printed
class K
end
def try
  x = yield
  x
rescue NoMethodError
  :nm
end
a = K.new
p(try { 3 > 2 })
p(try { puts a.zork })
begin
  puts a.zork
rescue NoMethodError => e
  p e.message
end
begin
  print a.zork
rescue NoMethodError => e
  p e.message
end
begin
  puts(1, a.zork)
rescue NoMethodError => e
  p e.message
end
begin
  puts 3.zork
rescue NoMethodError => e
  p e.message
end
