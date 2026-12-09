# A class put into a global's Array by an insert whose index and values are one splat.
class A
  def self.tag = :a
end

class B
  def self.tag = :b
end


$classes = [A, "text"]
args = [2, B]
$classes.insert(*args)
p $classes.last.tag

$front = [A]
$front.insert(*[0, B])
p $front.first.tag

# an index, then the values
$mid = [A]
$mid.insert(1, B)
$mid.each { |k| p k.tag }
