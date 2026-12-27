require "ostruct"
class Req
  def name = "req"
  def add(a, b) = a + b
end
def show
  p yield
rescue NoMethodError, ArgumentError, FrozenError => e
  puts "#{e.class}: #{e.message.sub(/for .*/, "")}"
end
def note(x)
  puts "arg #{x}"
  x
end
def pick(l, i)
  puts "recv"
  l[i]
end
j = ARGV.size
k = ->(s) { (ARGV[0] || s).to_sym }
os = OpenStruct.new(age: 3, items: [1, 2], who: nil, add: 7)
l = [os, Req.new, "text", 5]
# evaluated once, in order
show { pick(l, j).send(k["age"]) }
show { pick(l, j).send(k["late="], note("v")) }
show { pick(l, j).send(k["none"], note(1), note(2)) }
show { pick(l, j).send(k["age"], *[note(1)]) }
show { pick(l, j).send(k["age"], *[]) }
show { pick(l, j).send(k["opt="], a: note(1)) }
show { os.opt }
# a member whose value is nil, and one a class has a method of
show { l[j].send(k["who"]) }
show { l[j].send(k["add"]) }
show { l[j + 1].send(k["add"], 1, 2) }
# the others are as they were
show { l[j + 2].send(k["age"]) }
show { l[j + 3].send(k["age"]) }
show { l[j + 2].send(k["upcase"]) }
# operators and predicates are no members' writers
show { l[j].send(k["none?"]) }
show { l[j].send(k["+"], 1) }
# in a loop, with the collector running
s = 0
2000.times { |i| l[j].send(k["n="], "x" * (i % 50)); s += l[j].send(k["n"]).size }
p s
[:age, :late, :zip].each { |n| p l[j].send(n) }
p [:age, :late].map { |n| l[j].public_send(n) }
