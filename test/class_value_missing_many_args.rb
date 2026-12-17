# A method_missing split still has to attach the entire argument list
# to the error on a class that does not implement the hook.
class Hooked
  def self.method_missing(name, *args)
    [name, args.size]
  end
end
class Bare
end

def arg(n)
  $calls += 1
  n
end
$calls = 0
classes = [Hooked, Bare]
[0, 1, 2].each do |i|
  begin
    p classes[i].missing(arg(1), arg(2), arg(3), arg(4), arg(5),
                         arg(6), arg(7), arg(8), arg(9), arg(10),
                         arg(11), arg(12), arg(13), arg(14), arg(15),
                         arg(16), arg(17), arg(18), arg(19), arg(20),
                         arg(21), arg(22), arg(23), arg(24), arg(25),
                         arg(26), arg(27), arg(28), arg(29), arg(30),
                         arg(31), arg(32), arg(33), arg(34), arg(35),
                         arg(36), arg(37), arg(38), arg(39), arg(40),
                         arg(41), arg(42), arg(43), arg(44), arg(45),
                         arg(46), arg(47), arg(48), arg(49), arg(50))
  rescue NoMethodError => e
    p e.name, e.args.size, e.args.first, e.args.last
  end
end
p $calls
