# A method the program adds to Object under a name Array or Hash has too: a boxed receiver that is neither reaches it,
# where the call's dispatch raised NoMethodError (push, append, delete) or answered an empty Hash (merge). A builtin's
# own method, and a program class's, still come first.
class Plain
  def initialize = @a = 1
end

class Own
  def push(n) = [:own, n]
end

class Object
  def push(n) = [:push, n, self.class]
  def append(n) = [:append, n, self.class]
  def delete(n) = [:delete, n, self.class]
  def dig(n) = [:dig, n, self.class]
  def merge(n) = [:merge, n, self.class]
end

things = [Plain.new, 2, nil, :sym, 1.5]
things.each do |t|
  p t.push(5), t.append(6), t.delete(7), t.dig(8), t.merge(9)
end

p [Own.new, [1], 3].map { |t| t.push(4) }
p [[1, 2], Plain.new].map { |t| t.append(3) }
p [[1, 2], {2 => :two}, Plain.new].map { |t| t.delete(2) }
p [{a: 1}, Plain.new].map { |t| t.merge({b: 2}) }
q = Queue.new
[q, Plain.new].each { |t| t.push(1) }
p q.size
