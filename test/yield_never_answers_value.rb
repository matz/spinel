# A yield whose block leaves on every path has no value; the method around
# it uses the yield as an operand of one kind or another.
def add
  a = 1
  a = a * yield(1) + yield(2)
  a
end

p add { |x| break "s" }
p add { |x| if x == 1 then break x + 1 else break 3 end }
p add { |x| x }
p((add { |x| raise "k" } rescue 9))

def text = "a#{yield(1)}b"

p text { |x| break x }
p text { |x| x == 1 ? (break "q") : (break 2) }
p text { |x| x }
p((text { |x| raise "k" } rescue 9))

def orr = yield(1) || 5

p orr { |x| case x when 1 then break 3 else break 4 end }
p orr { |x| begin; break x; ensure; p 9; end }
p orr { |x| nil }

def cond = yield(1) ? 3 : 4

p cond { |x| break 7 }
p cond { |x| x == 2 }
p((cond { |x| raise "k" } rescue 9))

def pair
  a, b = yield(1)
  [a, b]
end

p pair { |x| break x + 4 }
p pair { |x| [x, 2] }
p((pair { |x| raise "k" } rescue 9))

def next_or_leave
  r = yield(1)
  r || 7
end

p next_or_leave { |x| next 4 if x == 1; break 3 }
p next_or_leave { |x| next if x == 1; break 3 }

def at
  a = [1, 2]
  a[yield(0)]
end

p at { |x| break 3 }
p((at { |x| begin raise "a" end } rescue $!))

# The arguments of an index run ahead of the check of its class.
a = [1, 2]
begin
  a[(puts "one"; nil)]
rescue TypeError => e
  puts e.message
end
begin
  a[(puts "one"; :s)] = (puts "two"; 1)
rescue TypeError => e
  puts e.message
end
begin
  a.freeze[(puts "one"; :s)] = 1
rescue => e
  puts e.class
end
