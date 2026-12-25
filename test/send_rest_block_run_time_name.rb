# A send by a name the run decides, on an Array, with a block that takes a
# lone rest: the walks of other names the program spells do not refuse it.
def pick(n) = ARGV.size > 9 ? :x : n

[3, 4, 5].__send__(pick(:each_slice), 2) { |*v| p v }
p [3, 4, 5].__send__(pick(:sort_by)) { |*v| -v[0] }
[3, 4].__send__(pick(:each_with_object), []) { |*v| p v }

# a lambda in a method, whose generator sends by such a name
class C
  def pairs(n)
    yield n
    yield n, 1
  end

  def later(name) = lambda { |r, n = :each, *a| Enumerator.new { |y| r.__send__(n, *a) { |*v| y.yield(*v) } } }.call(self, name, 3)
end
p C.new.later(pick(:pairs)).to_a

# one block both spliced into a walk and made a proc
p "ab".enum_for(pick(:each_char)).to_a
c = [3, "a"][0]
bad = c.to_enum(pick(:nope))
begin
  bad.to_a
rescue NoMethodError => e
  puts e.message
end
