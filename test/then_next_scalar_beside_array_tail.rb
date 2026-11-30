# A then or instance_exec block that ends in an Array and nexts a String,
# a Float or an Integer answers either value.
r = 1.then do |n|
  next "s" if ARGV.size > 99
  [n]
end
p r
p 1.then { |n| next "s" if n > 5; [n] }
p 9.then { |n| next "s" if n > 5; [n] }
p 9.then { |n| next 2.5 if n > 5; [n] }
p 9.then { |n| next if n > 5; [n] }
p 2.then { |n| next [n.to_s] if n > 5; [n] }
p 1.then { |n| next "s" if ARGV.size > 99; [n, "t"] }
p "a".then { |n| next 1 if ARGV.size > 99; [n] }
p 1.instance_exec(2) { |n| next "s" if ARGV.size > 99; [n] }
