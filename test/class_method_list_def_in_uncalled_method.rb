# A class method whose def is written in a top-level method nothing calls
# is in no list of the class's methods; one whose method runs, by name or
# by a name the run time gives, is listed once it has run
class Twice; end
def make_twice = (def Twice.v = 1)
def make_never = (def Twice.n = 0)
def make_w = (def Twice.w = 2)
def make_x = (def Twice.x = 3)
def show_twice
  p Twice.singleton_methods(false).sort
end
show_twice
send(:make_twice)
show_twice
m = ["make", "x"].join("_")
send(m)
show_twice
method(:make_w).call
show_twice
