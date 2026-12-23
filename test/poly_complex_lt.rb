xs = [Complex(1, 0), 2]
begin
  p xs[0] < xs[0]
rescue NoMethodError
  puts "NoMethodError"
end
