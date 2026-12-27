# Method#receiver of a Method captured on a constant naming a class: the
# class, a program's or a builtin's.
class Marked
  def self.cm = 1
end
k = Marked.method(:cm)
p k.receiver
p String.method(:name).receiver
p Marked.method(:cm).receiver.cm
module Box
  def self.tag = :box
end
p Box.method(:tag).receiver
