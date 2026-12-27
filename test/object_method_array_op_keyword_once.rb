# A method of Object under a name of Array's or Hash's, called with a keyword on a receiver of unknown class: the
# keyword's value is evaluated once.
class Plain
end

class Object
  def merge(k:) = [:merge, k]
  def delete(k:) = [:delete, k]
  def dig(k:) = [:dig, k]
  def push(n, k: 0) = [:push, n, k]
  def first(n, k: 0) = [:first, n, k]
  def fetch(n, k: 0) = [:fetch, n, k]
end

$count = 0
def step = $count += 1

things = [Plain.new, 2]
p things.map { |t| t.merge(k: step) }
p things.map { |t| t.delete(k: step) }
p things.map { |t| t.dig(k: step) }
p things.map { |t| t.push(1, k: step) }
p things.map { |t| t.first(1, k: step) }
p things.map { |t| t.fetch(1, k: step) }
p $count
