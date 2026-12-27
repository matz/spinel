# a method that hands its block on to one that yields, whose own block that yields calls the first again
def front(n, &b) = back(n, &b)

def back(n)
  v = yield
  front(n - 1) { yield } if n > 0
  v
end

p front(2) { 5 }
p back(1) { 6 }

def tail_front(n, &b) = tail_back(n, &b)

def tail_back(n)
  return yield(n) if n == 0
  tail_front(n - 1) { |x| yield(x + 1) }
end

x = tail_front(3) { |i| i * 10 }
p x

def nil_front(n, &b)
  nil_back(n, &b)
end

def nil_back(n)
  v = yield
  nil_front(n - 1) { n == 2 ? nil : yield } if n > 0
  p v
  v
end

nil_front(2) { 7 }

def f1(n, &b) = f2(n, &b)
def f2(n)
  v = yield
  f3(n - 1) { yield } if n > 0
  v
end
def f3(n, &b) = f4(n, &b)
def f4(n)
  v = yield
  f1(n - 1) { yield } if n > 0
  v
end
p f1(3) { 'a' }, f3(2) { 'b' }

class Walk
  def each_node(n, &b) = walk(n, &b)

  def walk(n, &blk)
    yield n
    [n - 1].each { |k| each_node(k) { |m| yield m } if k > 0 }
  end
end
Walk.new.each_node(3) { |n| p n }

begin
  front(2) { raise ArgumentError, 'out' }
rescue ArgumentError => e
  p e.message
end
p([1, 2].each { |i| front(1) { break i * 100 } })
