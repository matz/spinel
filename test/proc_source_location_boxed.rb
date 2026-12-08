# Proc#source_location of a value the compiler knows only as boxed -- an
# element of a mixed Array, a value of a Hash -- is the location of the
# block that made it, as for a typed Proc. A Method's is its def's. A
# Symbol's proc, a Hash's and a curried one are no block of the program:
# nil. Any other value has no such method.
def loc(pr)
  f, l = pr.source_location
  [File.basename(f), l]
end

def take(&b) = b
def target(x) = x

kept = [take { 6 }, ->(x) { x }, proc { 7 }, Proc.new { 8 }, lambda { 9 }]
p kept.map { |pr| loc(pr) }

table = { a: take { 10 }, n: 1 }
p loc(table[:a])

mixed = [1, "s", proc { 11 }, method(:target), :upcase.to_proc, ->(a, b) { a }.curry]
p loc(mixed[2])
p loc(mixed[3])
p mixed[4].source_location
p mixed[5].source_location
p((mixed[0].source_location rescue $!.class))
p((mixed[1].source_location rescue $!.message))

# a Hash passed with & and a curried proc, typed
p take(&{ a: 1 }).source_location
p ->(a, b) { a }.curry.source_location
p proc { |a, b| a }.curry.source_location
h = { b: 2 }
p take(&h).source_location

# a class of the program with a method of the name answers its own
class Spot
  def source_location = ["spot.rb", 1]
end
things = [Spot.new, proc { 12 }]
p things.map { |t| t.source_location.then { |f, l| [File.basename(f), l] } }
