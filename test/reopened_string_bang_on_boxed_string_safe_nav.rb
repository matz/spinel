# A String bang method the program redefines (with << redefined too),
# called on a String read out of a mixed Array (with &. on one that may be
# nil, as a statement and for its value): the program's method answers.
class String
  def <<(x)
  end
  def slice!(*)
    "overridden"
  end
  def squeeze!(*)
    self.concat("!")
    "sq"
  end
end
def mk(b) = b ? [+"abc", :emi][0] : nil
t = mk(true)
p t&.slice!(1)
p t
u = mk(true)
p u&.squeeze!
p u
v = mk(false)
p v&.slice!(1)
w = [+"xyz", 1][0]
p w.slice!(0)
p w
t2 = mk(true)
t2&.slice!(1)
p t2
