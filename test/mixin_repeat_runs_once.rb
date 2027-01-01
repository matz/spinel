# A module that two prepends of a class bring, or a prepend and then an include, is among its ancestors once.
T = [1].size == 1

module Loud
  def go = "loud(" + super + ")"
end

module Soft
  def go = "soft(" + super + ")"
end

class Base
  def go = "base"
end

# both in methods
class One < Base
  def go = "one(" + super + ")"
end
def one_first = One.prepend(Loud)
def one_second = One.prepend(Loud)
p One.new.go
one_second
p One.new.go
one_first
p One.new.go, One.ancestors.take(3)

# a prepend and an include, in methods
class Two < Base
  def go = "two(" + super + ")"
end
def two_prepend = Two.prepend(Loud)
def two_include = Two.include(Loud)
two_prepend
two_include
p Two.new.go

# the include first: the prepend adds the module again
class Three < Base
  def go = "three(" + super + ")"
end
def three_prepend = Three.prepend(Loud)
def three_include = Three.include(Loud)
three_include
three_prepend
p Three.new.go

# under conditions, with another module between
class Four < Base; end
class Four; prepend Loud if T; end
class Four; prepend Soft if T; end
class Four; prepend Loud if T; end
p Four.new.go

# the first prepend does not run: the second puts the module in front
class Five < Base; end
class Five; prepend Loud if !T; end
class Five; prepend Soft if T; end
class Five; prepend Loud if T; end
p Five.new.go
