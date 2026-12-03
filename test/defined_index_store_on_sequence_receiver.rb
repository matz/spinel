# defined? of an index store or a mutating call whose receiver is a
# parenthesised statement sequence looks the method up on the receiver's
# value, and answers "method" as it does for a plain receiver.
a = []
s = "ab".dup
h = {}
p defined?(a[0] = 1)
p defined?((0; a)[0] = 1)
p defined?((0; s)[0] = "x")
p defined?((0; h)[:k] = 1)
p defined?((0; s) << "x")
p defined?((0; s).concat("x"))
p defined?((0; a).push(1))
p defined?(((0; s)[0] = "x"))
p defined?((0; s).concat("x").size)

# the receiver is evaluated once; the call is not made
$n = 0
def bump(v) = ($n += 1; v)
p defined?((bump(0); s)[0] = "y")
p defined?((bump(0); a) << 9)
p $n, a, s

# the sequence as the whole value stays an expression
p defined?((0; s << "x"))
p s

# a call of the same shape outside defined? still mutates
(0; s)[0] = "z"
(0; a)[0] = 1
(0; s) << "!"
p s, a
