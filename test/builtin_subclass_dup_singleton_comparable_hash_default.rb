# spinel: share
# Builtin subclass singleton overrides of Comparable/Enumerable/Object methods,
# Hash#default on dup alongside zero-arg default calls, extra-required-param
# overrides (Range#to_a), and user __to_* singleton methods.

# Overrides of methods that come from Comparable and Enumerable
class W < String; end
w = W.new("m")
def w.<(o) = super
def w.!=(o, extra = 1) = :mine
def w.frozen?(extra = 1) = :mine
def w.__to_tag = "tag"
p [w < "z", w.dup < "z"]
p [w != "m", w.dup != "m", w.dup != "z"]
p [w.frozen?, w.dup.frozen?]
p w.__to_tag
begin
  w.dup.__to_tag
rescue NoMethodError
  puts "no_to_tag"
end

class T < Time; end
t = T.new(2026, 1, 2)
def t.<(o) = super
def t.between?(a, b) = super
p [t.dup < Time.at(0), t.dup.between?(Time.at(0), Time.at(9))]

class A < Array; end
a = A.new([3, 1, 2])
def a.entries = [0]
p [a.entries, a.dup.entries]

# A Hash read asks the singleton's default only on the original, even when
# zero-arg default calls exist elsewhere in the program.
class H < Hash; end
h = H.new { |_, k| "#{k}!" }
h[:a] = 1
def h.take(n = 1) = super
def h.default(k = nil) = "mine"
p Hash.new(3).default
p [h.dup.take(1), h[:x], h.dup[:x], h.dup.default]

h2 = H.new { |_, k| "p:#{k}" }
def h2.default(k = nil, z = 1) = "mine2"
p [h2[:y], h2.dup[:y]]

# One more required parameter than the builtin takes
class R < Range; end
r = R.new(1, 4)
def r.to_a(n) = super().first(n)
p r.to_a(2)
begin
  r.dup.to_a(2)
rescue ArgumentError => e
  puts e.message
end
