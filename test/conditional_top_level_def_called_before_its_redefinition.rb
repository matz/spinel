# A top-level def under an if, called before a later def of the same name,
# answers the version that ran (or raises where none did), and the later
# def answers after it.

if ARGV.empty?
  def g = 1
end
def h = g + 10
p g
p h
def g = 2
p g
p h
if ARGV.empty? then def k(x) = x * 3 end
p k(2)
def k(x) = x * 4
p k(2)
p((g2 rescue "none"))
if ARGV.size > 5 then def g2 = 1 end
p((g2 rescue "none"))
def g2 = 2
p g2
