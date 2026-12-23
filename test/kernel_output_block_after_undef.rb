# An output call with a block in value position, in a program whose macro
# takes a method of the same name away from another class by undef_method.
class A
  def self.drop(name) = undef_method(name)

  def puts = 1

  drop :puts
end

def say = puts("said") { raise "not called" }
p say
