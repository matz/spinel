# A Method of a method the program's Object reopening gives every object,
# captured on an instance of a class of the program or on a class, private
# or public.
class Object
  def pub_mark = [:pub, self.class]
  private def hidden_mark = :root
end
class Marked
  def initialize = @a = 1
end
class Plain
end
p Marked.new.method(:pub_mark).call
p Plain.new.method(:hidden_mark).call
p Marked.method(:pub_mark).call
p Marked.method(:hidden_mark).call
p String.method(:hidden_mark).call
p 42.method(:hidden_mark).call
[Marked, String, Marked.new, 42].each do |v|
  p v.method(:hidden_mark).call
end
m = Plain.new.method(:pub_mark)
p m.owner, m.name
module Kernel
  def kmark = :k
end
k = Marked.method(:pub_mark)
p k.owner, k.receiver
p Plain.new.method(:kmark).call
