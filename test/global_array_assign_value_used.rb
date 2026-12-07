# A class pushed onto a global's Array through the value of its assignment.
class A
  def self.tag = :a
end

class B
  def self.tag = :b
end


a = ($classes = [A, "text"])
a << B
p $classes.last.tag

b = $more = [A]
b.push(B)
$more.each { |k| p k.tag }

class Reg
  def self.set = @@list = [A]
  def self.all = @@list
end
Reg.set << B
p Reg.all.last.tag
