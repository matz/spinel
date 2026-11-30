# clamp and between? on a Float from an Integer local's arithmetic, which
# --int-overflow=promote holds boxed: the Float is unboxed for the method.
x = 2
p (x - 0.5).clamp(-1.0, 1.0)
p (x - 0.5).between?(-1.0, 1.0)
p (x * 0.5).clamp(-1.0, 1.0)
p (x - 0.5).clamp(-1, 1)
y = x - 0.5
p y.clamp(-1.0, 1.0)
p (3.0 - 2).clamp(-1.0, 1.0)
