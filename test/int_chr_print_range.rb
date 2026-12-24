n = 300
begin
  print n.chr
rescue RangeError => e
  puts "RangeError #{e.message}"
end
puts
