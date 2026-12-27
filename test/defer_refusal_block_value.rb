# spinel: defer-refusals
# A refused statement that is the value of a block given to a method whose
# yield is assigned (`r = yield` under a rescue) raises where it stands,
# with a value for the slot: it did not compile.
def show(lab)
  r = yield
  puts "#{lab} #{r.inspect}"
rescue StandardError => e
  puts "#{lab} #{e.class}"
end
show("a") { [1, 2].map { |x| x * 2 } }
show("n") { 3 }
show("s") { "s" }
if ARGV.size > 9
  show("b") { (1..3).lazy.zip(4..6).to_a }
  show("c") { (1..3).lazy.map { |x| x + 1 }.eager.map { |x| x * 2 } }
end
puts "done"
