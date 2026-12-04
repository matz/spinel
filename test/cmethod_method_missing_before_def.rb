# A class method called before its def has run reaches the class's
# method_missing, as CRuby's does, and the def once it has run: from a
# method's body and at the top level.
class Late
  def self.method_missing(name, *args) = [:late_hook, name, args]
end
def ask_late(x) = Late.later(x)
p ask_late(1)
p Late.later(0)
class Late
  def self.later(x) = [:later, x]
end
p ask_late(2)
p Late.later(3)
