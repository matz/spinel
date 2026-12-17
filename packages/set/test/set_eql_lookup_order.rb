# A member is found by lookup.eql?(member), the way CRuby's table compares the
# object asked for against the one it holds: an object whose eql? is its own
# finds a member whose eql? is Object's, and deletes it. The walk of a small
# Set and the index of a large one answer alike.
require "set"
obj = Object.new
other = Object.new
def obj.hash; 42 end
def other.hash; 42 end
def other.eql?(o) hash == o.hash end
small = Set["a", "b", obj]
p small.include?(other), small.include?(obj), small.include?(Object.new)
p small.delete(other).size
large = Set.new((1..20).to_a)
large << obj
p large.include?(other), large.size
large.delete(other)
p large.size
