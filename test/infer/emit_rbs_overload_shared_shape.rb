# --emit-rbs keeps each shape a redefined method takes, even when another
# method already has that shape: g's (Integer) -> Integer did not drop the
# second f's.
def g(x) = x + 1
def f(x) = x.to_s
p f(1)
def f(x) = x * 2
p f(3), g(1)
