# A builtin's Method on an instance variable's Array that a method fills
# from its Integer parameter: under --int-overflow=promote the Array is
# boxed, and the Method's wrapper, typed when it was made, read it as an
# Integer Array (a wrong size, or a crash). Its pin follows the receiver.
@a = []
def add(x) = @a << x
size = @a.method(:size)
first = @a.method(:first)
add(1); add(2)
p size.call, first.call, @a.method(:sum).call, @a.method(:include?).call(2)
@a.push(3)
p @a, size.call
@b = []
def put(x) = @b.push(x * 2)
put(5)
p @b.method(:last).call, @b.method(:map).call { |v| v + 1 }
