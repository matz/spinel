# Kernel.block_given? reads the method that calls it
def given = Kernel.block_given?
p Kernel.block_given?, given, given {}
def inner = [1].map { Kernel.block_given? }
p inner, inner {}
def twice = [block_given?, ::Kernel.block_given?]
p twice {}
