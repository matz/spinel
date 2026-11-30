methods = [Array.instance_method(:each).bind([1, 2])]
p methods[0].call { |x| p x }
p methods[0].call(&proc { |x| p x })
p methods[0].call

picked = [
  Array.instance_method(:map).bind([1, 2]),
  Hash.instance_method(:keys).bind({ a: 1 })
][ARGV.length]
p picked.call { |x| x * 2 }
