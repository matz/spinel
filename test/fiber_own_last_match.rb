# A Fiber has its own $~ (and $1, $` ...), as CRuby keeps one per fiber: it
# starts with none, a match inside it is not the resumer's, and the
# resumer's is not the fiber's. An Enumerator's block reads and writes the
# $~ of the frame it was made in.
"a" =~ /(a)/
f = Fiber.new do
  p $1
  "b" =~ /(b)/
  Fiber.yield
  p $1
  "c" =~ /(c)/
  :done
end
f.resume
p $1
p f.resume
p $1

def in_method
  "m" =~ /(m)/
  g = Fiber.new { p $1; "n" =~ /(n)/; Fiber.yield; p [$1, $~[0], $`] }
  g.resume
  p $1
  "o" =~ /(o)/
  g.resume
  p $1
end
in_method
p $~[0]

outer = Fiber.new do
  "x" =~ /(x)/
  inner = Fiber.new { p $1; "y" =~ /(y)/; Fiber.yield; p $1 }
  inner.resume
  p $1
  Fiber.yield
  inner.resume
  p $1
end
outer.resume
p $1
outer.resume
p $1

pr = proc { "q" =~ /(q)/; $1 }
h = Fiber.new { p pr.call; p $1 }
h.resume
p $1

t1 = Fiber.new { "t" =~ /(t)/; p $1; :t }
p t1.transfer
p $1

e = Enumerator.new { |y| "e" =~ /(e)/; y << $1; y << $1 }
p e.next
p $1
p e.next

th = Thread.new do
  "w" =~ /(w)/
  k = Fiber.new { p $1; "k" =~ /(k)/; :k }
  p k.resume
  $1
end
p th.value
p $1

# an Enumerator's block runs in the registers of the fiber it was made in,
# whichever fiber calls #next
"a" =~ /(a)/
e3 = Enumerator.new { |y| p [:gen, $1]; "e" =~ /(e)/; y << 1; y << 2 }
Fiber.new { "f" =~ /(f)/; e3.next; p [:consumer, $1] }.resume
p [:creator, $1]

# a Thread's match outlives a Fiber of its own that passes to another thread
"a" =~ /(a)/
t2 = Thread.new { "w" =~ /(w)/; Fiber.new { Thread.pass }.resume; p [:thread, $1] }
Thread.pass
t2.join
p [:main, $1]
