# A program's own block_given? on Object: a default that calls it stays
# that method's call, and is not read as Kernel's.
class Object; def block_given? = :mine; end
def m(x = block_given?) = x
p m
p m { }
