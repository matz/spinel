# A Proc whose last statement is a conditional that takes no arm, or an empty
# one, answers nil, whatever Proc its body called before.
wrap = proc { |v| [v] }
even = proc { |v| v.even? }

tail_if = proc { |x| wrap.call(x) if even.call(x) }
p tail_if.call(2), tail_if.call(1)
tail_unless = proc { |x| x unless even.call(x) }
p tail_unless.call(2), tail_unless.call(1)
ladder = proc do |x|
  wrap.call(x)
  if x == 1
  elsif x == 2
    5
  end
end
p ladder.call(1), ladder.call(2), ladder.call(3)
which = proc do |x|
  wrap.call(x)
  case x
  when 1
  when 2 then "two"
  end
end
p which.call(1), which.call(2), which.call(3)
rescued = proc do |x|
  wrap.call(x)
  begin
    raise "no" if x > 1
    4
  rescue
  end
end
p rescued.call(1), rescued.call(2)

def filter(fn, sink) = proc { |x| sink.call(x) if fn.call(x) }
out = []
keep = filter(even, proc { |x| out << x })
[1, 2, 3, 4].each { |x| keep.call(x) }
p out
p filter(even, wrap).call(1)
strict = lambda { |x| x if wrap.call(x).size > 3 }
p strict.call(1)

def hand(x, &b) = b.call(x)
p hand(1) { |x| x if wrap.call(x).size > 3 }
define_singleton_method(:made) { |x| x if wrap.call(x).size > 3 }
p made(1)
