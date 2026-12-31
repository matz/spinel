# spinel: gc-stress
# A String held in a temporary while the rest of its expression allocates --
# the left side of a `+`, a receiver, an argument -- stays alive and whole,
# in a loop, a block, a branch, a rescued body, a fiber and a thread, also
# where the String is changed, and its bytes moved, under the hold.

#: (Integer) -> String
def word(i) = "w#{i}" + "." * (i % 4)
def churn(n) = (0...n).map { |i| "c#{i}" * 3 }.join("-")

# nested, on every call
def nested(a, i)
  (a + (word(i) + churn(3) + (a + word(i + 1)).upcase)) + "/" + churn(2).downcase + a.strip
end
puts nested("  ab  ", 1), nested("x", 6)

# in a loop: each pass's temporary is the next one's garbage
i = 0
out = []
while i < 8
  out << word(i) + churn(i % 3) + "|" + word(i + 1).upcase
  i += 1
  next if i == 3
  out << word(i) + ("<" + churn(1) + ">") if i.even?
  break if i == 7
end
puts out

# in blocks, one inside the other
puts [3, 1].map { |a| [2, 5].map { |b| word(a) + (churn(a) + word(b)) + a.to_s }.join(word(a) + ",") }

# several on branches that may not run
def branches(k, s)
  if k == 0
    s + word(k) + churn(2)
  elsif k == 1
    (s + churn(1)).upcase + (word(k) + s)
  elsif k > 5
    k.even? ? s + churn(1) + word(k) : word(k) + (s + churn(2))
  else
    s
  end
end
puts (0..8).map { |k| branches(k, "s" + k.to_s) }

# the String a temporary names is changed, and moved, by what follows it
def grow(s)
  400.times { |j| s << "grow" << j.to_s }
  s.size.to_s
end
base = "held" + 1.to_s
puts base + ":" + grow(base) + ":" + churn(2)
puts base.size
t = 0
3.times { |r| s = "r" * 3 + r.to_s; t += (s + grow(s) + churn(2) + s[0, 5]).size }
p t

# left by a raise, and by a jump out of an ensure
def risky(n)
  churn(1) + word(n) + (n > 2 ? raise("no " + word(n) + churn(1)) : word(n))
rescue => e
  "rescued " + e.message + (churn(1) + word(n))
ensure
  $log = "ensured " + word(n) + churn(1)
end
(1..4).each { |n| puts risky(n) + "," + $log }

# held across a switch to another fiber
f = Fiber.new do |a|
  loop { a = "f" + a + (word(a.size) + Fiber.yield(word(2) + a + churn(1))) }
end
g = Fiber.new { |a| loop { a = churn(1) + (a + Fiber.yield(a + "g")).upcase } }
puts f.resume("0"), g.resume("1"), f.resume("2" + churn(1)).size, g.resume("3" + churn(1)), f.resume("4").size

puts (0...3).map { |k| Thread.new(k) { |q| (0...5).map { |j| word(q) + (churn(j) + word(j)) + q.to_s }.last } }.map(&:value)

# recursion: each frame's own slot
def deep(n) = n == 0 ? churn(1) : word(n) + (deep(n - 1) + word(n)) + "#{n}"
puts deep(12)
