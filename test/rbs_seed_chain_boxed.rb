# A chain of methods whose inline RBS declares an Integer parameter, handed a
# value that may be a String (an element of a mixed Array). Each declared
# type is dropped once a box reaches it, one link after another: every link
# has to take the String through as it is, as CRuby does (RBS is not checked
# at run time), to the end of the chain.
#: (Integer) -> untyped
def link6(x) = x
#: (Integer) -> untyped
def link5(x) = link6(x)
#: (Integer) -> untyped
def link4(x) = link5(x)
#: (Integer) -> untyped
def link3(x) = link4(x)
#: (Integer) -> untyped
def link2(x) = link3(x)
#: (Integer) -> untyped
def link1(x) = link2(x)

v = [1, "many"][ARGV.size + 1]
p link1(v)
p link1(7)
