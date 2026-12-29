# A loop over a constant Hash of Arrays that defines methods is refused where the
# answer of another iteration, the Hash itself, gets a new entry: the method keeps
# the Array the block was given.
class Kept
  T = { a: [1] }
  T.each { |name, value| define_method(name) { value } }
  def self.replace
    T.each_pair {}[:a] = [2]
  end
end
Kept.replace
p Kept.new.a
