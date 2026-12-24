# Defs under run-time conditions, none of which ran: the superclass whose
# method runs is the one the class names, not another class of that name, and
# a method the program removes does not answer

module Left
  class Parent
    def m = :left
  end
  class Kid < Parent
    def m = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def m = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end

module Right
  class Parent; end
  class Kid2 < Parent
    def m = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def m = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
    def go = m
  end
end

begin
  p Right::Kid2.new.go
rescue NameError => e
  puts e.class, e.message
end

# a class of the program's that has a builtin's name
module X
  class Array
    def size = :mine
  end
  class In < Array
    def size = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end
p X::In.new.size

class P
  def gone = 9
  remove_method :gone
end
class C < P
  def gone = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def gone = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  def go = gone
end
begin
  p C.new.go
rescue NameError => e
  puts e.class, e.message
end

# the class of the name at the top level is written first
class Outer
  def far = :far
end
module Z
  class Outer; end
  class Kid < Outer
    def far = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def far = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
    def go = far
  end
end
begin
  p Z::Kid.new.go
rescue NameError => e
  puts e.class, e.message
end

# a class of the program's named BasicObject is an Object
module B
  class BasicObject; end
  class Kid < BasicObject
    def frozen? = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def frozen? = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end
p B::Kid.new.frozen?

# a method of a class whose own superclass is written under a path
module Q
  class Base; end
end
class Mid < Q::Base
  def near = :near
end
class Low < Mid
  def near = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def near = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end
p Low.new.near

# the superclass is the class that has the name when the class is opened
class Same
  def same = :outer
end
module N1
  class Same < Same
    def same = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def same = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
  class Same; end
end
p N1::Same.new.same

class Later
  def later = :outer
end
module N2
  class Kid < Later
    def later = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def later = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
  class Later; end
end
p N2::Kid.new.later

# a class inside its superclass
class Around
  def round = :around
  class In < Around
    def round = 1 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
    def round = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
  end
end
p Around::In.new.round
