# a `[]=` on an Integer that may hold nil is refused: the raise would name neither
def f(n) = n > 0 ? n : nil
a = f(0)
a[0], x = 1, 2
