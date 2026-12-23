# Array#push's Method on an instance variable's Array that a method fills
# from its Integer parameter: under --int-overflow=promote the Array is
# boxed, and the typed-array adapter the Method was left to takes only an
# Integer or a String Array, so it bound no function (NoMethodError).
@a = []
def add(x) = @a << x
push = @a.method(:push)
add(1)
push.call(2)
p @a, push.call(3, 4), push.arity, push.owner
held = [push][0]
held.call(5)
p @a, @a.size
[6, 7].each(&push)
p @a.last(2), @a.sum
