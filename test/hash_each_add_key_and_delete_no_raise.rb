h = {a: 1, b: 2, c: 3}
n = 0
begin
  h.each { |k, v| n += 1; h[:new] = 1 if n == 1; h.delete(:c) if n == 1 }
  puts "ok n=#{n} #{h.keys.inspect}"
rescue => e
  puts "#{e.class} n=#{n}"
end
g = {a: 1, b: 2, c: 3}; m = 0
begin
  g.map { |k, v| m += 1; g[:new] = 1 }
  puts "ok m=#{m}"
rescue => e
  puts "#{e.class} m=#{m}"
end
