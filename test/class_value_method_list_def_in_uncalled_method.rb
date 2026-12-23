# The class-side list of a Class value that may also be nil, read in a
# method, leaves out a class method whose def is written in a top-level
# method nothing calls
class Twice; end
def make_twice = (def Twice.v = 1)
def show_twice = p((k = Twice; k = nil if ARGV.size > 99; k).singleton_methods(false))
show_twice
def show_all = p((k = Twice; k = nil if ARGV.size > 99; k).singleton_methods.include?(:v))
show_all
