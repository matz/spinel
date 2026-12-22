# An output call with a block in value position, in a program that takes a
# method of the same name away from another class by an `undef` in a
# class_eval.
class B
  def puts = 2
end
B.class_eval { undef puts }

def say = puts("said") { raise "not called" }
p say
