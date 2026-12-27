# A small method that calls a yielding method is spliced with that method's
# body. A body that takes a jump handler (catch, synchronize, a walk of an
# Enumerator) must keep the small method from being forced inline: gcc
# refused the C.
def picked(re) = ["a", "b"].each.grep(re)
def dropped(re) = ["a", "b"].each.grep_v(re)
p picked(/a/), dropped(/a/)

def caught(n)
  x = 0
  catch(:done) do
    x += n
    throw :done if n > 1
    x += 10
  end
  yield x if block_given?
  x
end
def catches(n) = caught(n)
p catches(1), catches(2), caught(3) { |x| p [:block, x] }

LOCK = Mutex.new
def locked(n)
  x = LOCK.synchronize { n + 1 }
  yield x if block_given?
  x
end
def locks(n) = locked(n)
p locks(4)

def drained(e)
  x = 0
  loop { x += e.next }
  yield x if block_given?
  x
end
def drains(e) = drained(e)
p drains([1, 2, 3].each)

def member(e)
  x = e.include?(2)
  yield x if block_given?
  x
end
def has(e) = member(e)
p has([1, 2].each), has([3].each)

def kept(a)
  a.select! { |v| v > 1 }
  yield a if block_given?
  a
end
def keeps(a) = kept(a)
p keeps([1, 2, 3])

# the handler stands in a method that the yielding method calls
def parsed(s)
  x = begin
    Integer(s)
  rescue ArgumentError
    -1
  end
  yield x if block_given?
  x
end
def twice(s)
  y = parsed(s) * 2
  yield y if block_given?
  y
end
def doubled(s) = twice(s)
p doubled("4"), doubled("z")

# two yielding methods that call each other
def even(n)
  x = n > 0 ? odd(n - 1) : :even
  yield x if block_given?
  x
end
def odd(n)
  x = n > 0 ? even(n - 1) : :odd
  yield x if block_given?
  x
end
def parity(n) = even(n)
p parity(4), parity(3)
