# A loop over a constant Hash of Arrays that defines methods is refused where an
# Enumerator's each answers the Hash itself to a local that changes it.
class Walked
  T = { a: [1] }
  T.each { |name, value| define_method(name) { value } }
  def self.replace
    t = T.each_key.each { |k| k }
    t[:a] = [2]
  end
end
Walked.replace
p Walked.new.a
