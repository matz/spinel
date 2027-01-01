# A def of a Kernel function's name under a condition the run decides: the function answers where the def did not run.
class Cond0
  if ARGV.size > 3
    def puts(*a) = 1
  end
  def go = puts("hi")
end
Cond0.new.go
class Cond1
  if ARGV.size > 3
    def format(*a) = 3
  end
  def go = format("%03d", 5)
end
p Cond1.new.go
class Cond2
  unless ARGV.size > 3
    def print(*a) = $stdout.puts("P", *a)
  end
  def go = print(1, 2)
end
Cond2.new.go
class Cond3
  if ARGV.size > 3
    def open(*a) = 1
  end
  if ARGV.size < 3
    def sprintf(*a) = [:s, a]
  end
  def go = open("/dev/null") { |f| f.read }
  def go2 = sprintf("%d", 3)
end
p Cond3.new.go, Cond3.new.go2
