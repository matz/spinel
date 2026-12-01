# Compiled with --defer-refusals: a refused call inside an instance_eval
# block leaves the block's frame, and a lazy chain in a later method read
# the self of the dead frame (C that fails to compile).
# spinel: defer-refusals: 2:[3, 6] NotImplementedError done
class Box
  def initialize; @k = 10; end
end

def bad = Box.new.instance_eval { proc { @k }.ruby2_keywords }

class Foo
  def initialize; @k = 3; end
  def good
    lz = (1..2).lazy.map { |i| i * @k }
    lz.to_a
  end
end

p Foo.new.good
begin
  bad
rescue NotImplementedError => e
  puts e.class
end
puts "done"
proc { "a" }.ruby2_keywords
puts "not reached"
