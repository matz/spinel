# A def of a Kernel function's name under a run-time condition: before the
# def runs, and when its branch does not run, the builtin answers.
p 5.instance_eval { `echo a` }
p format("%d-%s", 1, "x")
module Kernel
  if ARGV.empty?
    def `(c) = "K #{c}"
  end
  if ARGV.size > 3
    def format(*a) = "K #{a}"
  end
end
p 5.instance_eval { `echo c` }
p format("%d-%s", 2, "y")
class Object
  if ARGV.size > 3
    def sprintf(f, *a) = "O #{f}"
  end
end
p sprintf("%03d", 7)
if ARGV.size > 3
  def rand(n) = 99
else
  def rand(n) = n * 2
end
p rand(4)
