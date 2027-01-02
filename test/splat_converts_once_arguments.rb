# ...beside a block, another argument, a safe navigation, and where no class has a method of the name
class Conv
  def to_a
    puts "to_a"
    [1, 2]
  end
end
def arg(x)
  puts "arg"
  x
end
def s(e, a) = e.slice(*a) { raise }
def b(e, a) = e.values_at(*a, arg(0))
def c(e, a) = e&.fetch(*a)
def d(e, a) = e.each_slice(*a).to_a
a = ARGV.empty? ? Conv.new : 1
p s([1, 2, 3, 4], a), b([5, 6, 7], a), c(nil, a), c([1, 2, 3], a), d([1, 2], [1])
def u(e, a)
  a = a.itself
  e.slice(*a)
end
p u([1, 2, 3, 4], a)
