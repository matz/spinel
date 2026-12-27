# a program that defines its own pp calls it: the pp package stays out
def pp(*args)
  puts "own pp #{args.inspect}"
  args.size == 1 ? args[0] : args
end

pp ["a" * 30, "b" * 30, "c" * 30]
p pp(1, 2)
