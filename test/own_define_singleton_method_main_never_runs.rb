def define_singleton_method(name, &blk)
  puts "own definer: #{name}"
end
define_singleton_method(:m) { 1 }
puts "end"
