# A singleton list asked of a value that may be a class (a local that may be
# nil) lists a class method a top-level method defines only once that
# method has run, as the list on the class's constant does, in a method
# or at the top level; and its presence leaves the constant's list as it is.
class Twice; end
def make_v = (def Twice.v = 1)
def make_w = (def Twice.w = 2)
def make_x = (def Twice.x = 3)
def make_never = (def Twice.n = 0)
def show_const = p(Twice.singleton_methods(false).sort)
def show_boxed = p((k = Twice; k = nil if ARGV.size > 99; k).singleton_methods(false).sort)
def show_local
  k = Twice
  k = nil if ARGV.size > 99
  p k.singleton_methods.sort
end
show_const
show_boxed
show_local
make_v
show_const
show_boxed
send(["make", "x"].join("_"))
show_boxed
method(:make_w).call
show_const
show_boxed
show_local
