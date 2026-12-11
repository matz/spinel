# defined? of a builtin's singleton at another count than a later public def takes answers the builtin's method.
def dk = defined?(Kernel.format)
p dk
def Kernel.format(x, y) = "mine"
p dk, Kernel.format(1, 2)
