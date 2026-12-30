# any?, all?, none? and one? given keywords, a Hash pattern, on a receiver of several classes
def all(x)
  p [x.any?(k: 1), x.all?(k: 1), x.none?(k: 1), x.one?(k: 1)]
end
[[{ k: 1 }, 2], [{ k: 1 }], [{ k: 1 }, { k: 1 }], [], 5..6, { a: 1 }].each { |x| all(x) }

# and beside a class with methods of the names
class Own
  def any?(*a, **k) = [:any?, a, k]
  def all?(*a, **k) = [:all?, a, k]
  def none?(*a, **k) = [:none?, a, k]
  def one?(*a, **k) = [:one?, a, k]
end
def say(v)
  puts "say #{v}"
  v
end
def beside(x)
  p [x.any?(k: 1), x.all?(k: 1), x.none?(k: 1), x.one?(k: 1)]
  p x.any?(k: say("s"), "j" => 2)
end
def through(x, *a) = x.any?(*a, k: 1)
[Own.new, [{ k: 1 }, 2], [{ k: "s", "j" => 2 }], 5..6].each do |x|
  beside(x)
  p through(x)
end
