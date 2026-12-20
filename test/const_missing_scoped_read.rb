# A scoped read `P::NAME` of a name P does not hold calls P's const_missing,
# as a bare read in P's body does: from the top level, from a method, through
# a subclass that inherits the hook, and on a module. A name P holds is
# read as before.
class C
  def self.const_missing(name)
    "missing #{name}"
  end
  FOUND = :found
end

class D < C
end

module M
  def self.const_missing(name) = [:m, name]
end

p C::FOO
p C::FOUND
p D::BAR
p M::BAZ

def read_later = C::LATER
p read_later

