begin
  p Process.clock_gettime(1, x: 1).class
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
