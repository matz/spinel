# A def of a Kernel function's name under a run-time condition, at the
# top level or in a reopened Kernel or Object: where the def has not
# run, the call reaches Kernel's own function.
p 5.instance_eval { `echo a` }
module Kernel
  if ARGV.size > 99
    def `(c) = "K #{c}"
  end
  if ARGV.empty?
    def sprintf(*a) = "own sprintf"
  end
end
p 5.instance_eval { `echo b` }
p `echo c`
p sprintf("%d", 1)
p 5.instance_eval { sprintf("%d", 2) }

class Object
  if ARGV.size > 99
    def format(*a) = "own format"
  end
end
p format("%d", 3)
class Foo
  def go = format("%03d", 7)
end
p Foo.new.go

if ARGV.size > 99
  def rand(n) = 4
end
p rand(1)
