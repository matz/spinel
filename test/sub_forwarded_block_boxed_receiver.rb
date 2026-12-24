# sub and sub! with a splat and a forwarded block on a receiver of no one class:
# the pattern alone is right beside a block, and an ArgumentError without one
x = ["one two", 1].first
def a(t, *args, &b) = t.sub(*args, &b)
def b!(t, *args, &b)
  s = t.dup
  [s.sub!(*args, &b), s]
end
def none(t, *args, &b)
  t.sub(*args, &b)
rescue ArgumentError => e
  e.message
end
p a(x, "o", "3")
p a(x, "o") { "2" }
p b!(x, "o", "3")
p b!(x, "z") { "2" }
p b!(x, /t\w+/) { |m| m.upcase }
p none(x, "o")
p none(x, "o") { "4" }
p none(x, "o", "5") { "6" }

# a nil pattern beside a block is a TypeError, also where it sits in a String slot
def opt(t, x = "o", *args, &b) = t.sub!(x, *args, &b)
def plain(t, x) = t.gsub(x) { "2" }
z = +"one two"
p((opt(z, nil) { "2" } rescue $!.class))
p opt(z) { "2" }
p plain(x, "o")
p((plain(x, nil) rescue $!.message))
