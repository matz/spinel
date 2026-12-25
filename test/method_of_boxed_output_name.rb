# A Method named as one of Kernel's output functions, called with a block, on
# a value that may be Kernel, in a program with a to_proc of its own.
class Conv
  def to_proc = proc { |x| x }
end
class Out
  def puts(*a, &b) = [:puts, a, b&.call]
  def print(*a, &b) = [:print, a, b&.call]
  def printf(*a, &b) = [:printf, a, b&.call]
  def warn(*a, &b) = [:warn, a, b&.call]
  def p(*a, &b) = [:p, a, b&.call]
end
x = [Out.new, Kernel, Conv, 1][ARGV.size]
%i[puts print printf warn p].each do |name|
  m = x.method(name)
  p m.call { 1 }
  p m.call
end
p [4].map(&Conv.new)
# The same of a call that is given a local's Proc, or a block of its own.
pr = proc { 5 }
p x.puts(&pr), x.print(1, &pr), x.printf(&pr), x.warn(&pr), x.p(&pr)
p x.puts { 6 }, x.p(2) { 7 }
