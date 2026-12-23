# Exception#== compared the class and the message alone; CRuby compares
# the backtrace too, so an exception given one by #set_backtrace differed
# from one given none, and two raised at different lines differ.
one = RuntimeError.new("m"); one.set_backtrace ["a:1"]
two = RuntimeError.new("m"); two.set_backtrace nil
three = RuntimeError.new("m"); three.set_backtrace ["a:1"]
four = RuntimeError.new("m"); four.set_backtrace ["b:2"]
p one == two, one == three, one == four, two == RuntimeError.new("m")
p one != two, one.eql?(three), one.equal?(three)
p RuntimeError.new("m") == RuntimeError.new("n"), RuntimeError.new("m") == StandardError.new("m")
e1 = begin; raise "x"; rescue => e; e; end
e2 = begin; raise "x"; rescue => e; e; end
p e1 == e1, e1 == e2
five = RuntimeError.new("m"); five.set_backtrace ["a:1", "c:3"]
p one == five, [one, two].include?(three), [one, two].include?(four)
