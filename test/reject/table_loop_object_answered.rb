# A loop over a constant Hash of Arrays that defines methods is refused where a
# method answers the Hash itself, which its caller may change.
class Answered
  T = { a: [1] }
  T.each { |name, value| define_method(name) { value } }
  def self.all = T.each { |k, v| v }
end
Answered.all[:a] = [2]
p Answered.new.a
