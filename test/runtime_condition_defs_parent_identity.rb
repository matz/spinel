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
