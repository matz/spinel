# A subclass's prepended module answers first, its super reaching the
# subclass's own method.
def name = "top"
public :name
class Base; end
class Ints < Base; def name = "ints"; end
module Pre; def name = "pre+" + super; end
class Ints2 < Base; prepend Pre; def name = "i2"; end
#: (Base) -> void
def go(x)
  puts x.name
end
go(Ints.new)
go(Base.new)
go(Ints2.new)
