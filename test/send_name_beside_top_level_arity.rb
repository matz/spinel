# A name sent at run time reaches the builtin's method beside a top-level def of that name that takes another count.
def size(a) = a
def first(a, b) = [a, b]
def select(x) = "top #{x}"
def map(x) = "top #{x}"

def pub(o, n) = o.public_send(n)
def snd(o, n) = o.__send__(n)
def blk(o, n, &b) = o.public_send(n, &b)
def sblk(o, n, &b) = o.__send__(n, &b)

%w[size upcase].each { |m| p pub("abc", m) }
[[1], "ab", { a: 1 }].each { |o| p pub(o, :size) }
[:size, :first].each { |m| p [4, 5].public_send(m) }
p pub(1..3, :first), snd([1, 2], :first)
begin
  snd(5, :first)
rescue ArgumentError => e
  puts e.message
end

p blk([1, 2], :select) { |x| x > 1 }, blk([1, 2], :map) { |x| x > 1 }
p blk({ a: 1 }, :select) { |k, x| x > 0 }
p sblk([1, 2], :map) { |x| x * 2 }, sblk({ a: 1 }, :map) { |k, x| [k, x] }, sblk(1..3, :map) { |x| x + 1 }
