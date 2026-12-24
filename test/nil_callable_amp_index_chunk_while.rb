def mk(f) = f ? proc { |x| x } : nil
b = mk(ARGV.size > 5)
r = [1, 2].index(&b)
puts r.class
begin
  puts [1, 2].chunk_while(&b).class
rescue ArgumentError
  puts "ArgumentError"
end
