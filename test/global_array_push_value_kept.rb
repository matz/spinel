# A class pushed onto a global's Array through the value a push answers.
class A
  def self.tag = :a
end

class B
  def self.tag = :b
end


$classes = [A, "text"]
a = $classes.push(A)
a << B
p $classes.last.tag

$un = [A]
b = $un.unshift(A)
b.unshift(B)
p $un.first.tag

$cat = [A]
$cat.concat([A]) << B
p $cat.last.tag

$ins = [A]
($ins.insert(0, A)).push(B)
p $ins.last.tag

$sh = [A]
($sh << A) << B
$sh.each { |k| p k.tag }

# a push whose value is dropped
$plain = [A]
$plain << B
$plain.push(A)
$plain.each { |k| p k.tag }
