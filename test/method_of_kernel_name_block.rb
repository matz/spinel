# A Method of the program's own method named as one of Kernel's functions,
# taken on a value of no known class, hands its call's block on.
class Conv
  def to_proc = proc { |x| x + 1 }
end
class Out
  def puts(*a, &b) = [:puts, a, b&.call]
  def print(a) = [:print, a, yield(a)]
  def warn(*a) = [:warn, a, block_given?]
  def format(s, k: 0, &b) = [:format, s, k, b ? b.call(k) : nil]
  def rand(n = 1) = block_given? ? yield(n) : n
  def raise(*a) = [:raise, a, block_given?]
end
class Sub < Out
  def puts(*) = [:sub, super]
end
def calls(x, i)
  p x.method(:puts).call { 1 }
  p x.method(:puts).call(1, 2) { i }
  p x.method(:puts).call
  p x.method(:print).call(3) { |v| v * 2 }
  p x.method(:warn).call("w") { }, x.method(:warn).call("w")
  p x.method(:format).call("s", k: 2) { |k| k + 1 }
  p x.method(:rand).call(5) { |n| n + 1 }, x.method(:rand).call(5)
  p x.method(:raise).call(1) { }
  b = proc { :held }
  m = x.method(:puts)
  p m.call(&b), m.call(&nil), m.to_proc.call { :lambda }
  p [7].map(&x.method(:rand))
end
calls([Out.new, 1][ARGV.size], 0)
calls([Sub.new, "s"][ARGV.size], 1)
def each_kind(v) = v.method(:puts)
each_kind([$stdout, Out.new][ARGV.size]).call("to the stream")
each_kind([Object.new, Out.new][ARGV.size]).call("Kernel's")
p [1].map(&Conv.new)
