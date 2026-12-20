# A yielding method whose Float answer can be nil (a rescue arm) and
# whose value no caller reads, called with a block that may break: the
# rescued call's nil is no operand.
fs = [1.5, 0.5]
def t = (p yield) rescue puts("err")
[5, 1].each do |j|
  s = fs[j]
  t { break 0 if ARGV.size > 99; [1, 2].sum(s) }
end
[5, 1].each do |j|
  s = fs[j]
  t { break 0 if ARGV.size > 99; s + 1 }
  nil
end
x = t { break 0 if ARGV.size > 99; 1.5 }
p x
s = fs[5]
t { break 0 if ARGV.size > 99; s + 1 }
