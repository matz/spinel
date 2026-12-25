require "delegate"
d = SimpleDelegator.new("hello")
puts d.to_s.sub(/:0x\h+/, "")
puts "#{d}".sub(/:0x\h+/, "")
p d <=> "hellp"
