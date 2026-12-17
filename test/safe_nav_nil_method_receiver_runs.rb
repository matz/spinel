# The receiver of a `&.` call runs even where it is a method that always
# answers nil.
def f
  puts "called"
  nil
end
f&.foo
p f&.size
x = f&.upcase
p x
$n = 0
def g = ($n += 1; nil)
g&.<<("a")
g&.<<("a")&.<<("b")
p $n
def h
  puts "h"
  nil if ARGV.size < 100
end
p h&.length
y = nil
p y&.foo
p :done
