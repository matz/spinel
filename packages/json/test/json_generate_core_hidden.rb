# JSON.generate(x) while the program has it private.
require "json"
def go(x)
  puts JSON.generate(x)
rescue NoMethodError => e
  puts e.message
end
go([1])
module JSON; private_class_method :generate; end
go([2])
module JSON; public_class_method :generate; end
go([3])
