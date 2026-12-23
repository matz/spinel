# Several defs of a name under run-time conditions are refused presence
# questions only where nothing else has the name: another class's
# unconditional def of it, or a builtin superclass's method, answers
# true whether or not the branches ran

class A
  def self.g = 1
end

class B
  def self.g = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def self.g = 3 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end

class D < Array
  def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
  def size = 3 if ENV["SPINEL_TEST_UNSET_VARIABLE_2"]
end

p A.respond_to?(:g)
p A.g
p D.new.respond_to?(:size)
