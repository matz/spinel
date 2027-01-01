# A `for` over an Array calls the #each the program gives Array.
class Array
  def each
    puts "own"
    yield 9
  end
end
for q in [3, 4] do p q end
p q
def walk(x)
  for v in x do p v end
end
walk(["a"])
walk(1..2)
