o = [Object.new, "str"].last
begin
  o[:k] = 1
  puts "ok"
rescue => e
  puts e.class
end
