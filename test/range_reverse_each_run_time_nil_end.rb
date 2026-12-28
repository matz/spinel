# A Range whose end the run time finds nil has none to start from, though the block is empty
none = [nil, 3][ARGV.size]
begin
  (1..none).reverse_each { }
rescue TypeError => e
  puts e.message
end
last = [3, nil][ARGV.size]
p (1..last).reverse_each { }
