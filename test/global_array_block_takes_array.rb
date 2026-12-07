# A class pushed onto a global's Array by a block the Array is handed to.
class A
  def self.tag = :a
end

class B
  def self.tag = :b
end


$classes = [A, "text"]
$classes.tap { |a| a << B }
p $classes.last.tag

$th = [A]
$th.then { |a| a.push(B) }
p $th.last.tag

add = proc { |a| a << B }
$pr = [A]
$pr.tap(&add)
p $pr.last.tag

# each hands its block the elements
$each = [A]
$each << B
$each.each { |k| p k.tag }
p $each.map { |k| k.tag }
