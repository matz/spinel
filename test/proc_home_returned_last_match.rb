# A proc reads and writes $~ of the method it was made in, also after
# that method has returned: the registers the method left, not its caller's.

def make
  "m" =~ /(m)/
  -> { r = $1; "x" =~ /(x)/; r }
end
pr = make
"c" =~ /(c)/
p pr.call      # "m": what make left
p $1           # "c": the caller's own
p pr.call      # "x": the lambda's own match, kept in make's

# a method with no match of its own leaves none
def make_none
  -> { $1 }
end
q = make_none
"z" =~ /(z)/
p q.call

# two procs made in one call share its registers
def pair
  "p" =~ /(p)/
  [-> { "w" =~ /(w)/ }, -> { $1 }]
end
w, r = pair
p r.call
w.call
p r.call
p $1

# each call is a home of its own
def counter(s)
  s =~ /(.)/
  -> { $1 }
end
a = counter("a")
b = counter("b")
p [a.call, b.call]

# a proc made inside one whose home returned has that home too
def outer
  "o" =~ /(o)/
  -> { -> { $1 } }
end
p outer.call.call

# a home left by a raise
def raising(out)
  "e" =~ /(e)/
  out << -> { $1 }
  raise "boom"
end
box = []
begin
  raising(box)
rescue
end
"r" =~ /(r)/
p box[0].call
p $1

# many homes, collected in between
procs = (1..200).map { |i| counter(i.to_s) }
GC.start
p procs.map(&:call).last(3)

# a proc of a returned home called while a sibling runs for that home: the
# sibling's registers, live in the frame it called through, not the saved
def helper(pr)
  "h" =~ /(h)/
  v = pr.call
  [v, $1]
end
def siblings
  "m" =~ /(m)/
  reader = -> { $1 }
  writer = -> { "y" =~ /(y)/; $1 }
  [reader, -> { "x" =~ /(x)/; [helper(reader), $1] }, -> { "x" =~ /(x)/; [helper(writer), $1] }]
end
reader, via_reader, via_writer = siblings
p via_reader.call
p reader.call
p via_writer.call
p reader.call
