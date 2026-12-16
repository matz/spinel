pairs = [["a", 1], ["b", 2], ["b", 3]]
p pairs.rindex { |*args| args.size == 1 && args.first[0] == "b" }
p pairs.rindex { |name, n = 0| name == "b" && n == 2 }
p pairs.rindex { |*args| args == [["c", 4]] }
