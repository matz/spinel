# A call with a literal block on a receiver that reaches method_missing, in a
# method whose parameter is the receiver: the block goes to the hook, and
# return, break and next in it act as in CRuby.
class W
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end

def finder(w)
  w.each { |x| return x if x > 1 }
  :none
end

def show(w)
  w.each { |x| p x }
  :shown
end

def tail_each(w)
  w.each { |x| p x }
end

def first_big(w)
  w.each { |x| break x * 10 if x > 1 }
end

def skip_big(w)
  w.each { |x| next if x > 1; p x }
  :skipped
end

def mapped(w)
  w.map { |x| return x if x > 2; x * 2 }
end

def index_of_big(w)
  w.each_with_index { |x, i| return i if x > 1 }
  :none
end

def picked(w)
  w.select { |x| return :early if x > 2; x > 1 }
end

def kept(w)
  r = w.each { |x| p x }
  r
end

def doubled(w)
  w.sum { |x| x * 2 }
end

def each_sym(w)
  w.each(&:display)
  puts
  :sym
end

p finder(W.new([1, 2, 3]))
p finder(W.new([1, 1]))
p show(W.new([1, 2, 3]))
p tail_each(W.new([4, 5])).class
p first_big(W.new([1, 2, 3]))
p skip_big(W.new([1, 2, 3]))
p mapped(W.new([1, 2, 3])), mapped(W.new([1, 2]))
p index_of_big(W.new([1, 2, 3]))
p picked(W.new([1, 2, 3])), picked(W.new([1, 2]))
p kept(W.new([6]))
p doubled(W.new([1, 2, 3]))
p each_sym(W.new([1, 2, 3]))
w = W.new([7, 8])
w.each { |x| p x }
p(w.map { |x| x + 1 })
