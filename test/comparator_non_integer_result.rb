a = [3, 1, 2]
begin
  p a.sort { |x, y| "a" }
rescue => e
  puts "#{e.class}"
end
b = proc { |x, y| "a" }
begin
  p a.sort(&b)
rescue => e
  puts "#{e.class}"
end
begin
  p a.max(&b)
rescue => e
  puts "#{e.class}"
end
