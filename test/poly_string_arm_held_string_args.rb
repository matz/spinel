# A String among receivers of a name the program's class has, called with Strings read out of an Array: the String's
# own arm reads each argument the dispatch holds
class Own
  def start_with?(*a) = [:start_with?, a]
  def end_with?(*a) = [:end_with?, a]
  def center(n, s) = [:center, n, s]
  def tr(a, b) = [:tr, a, b]
  def sub(a, b) = [:sub, a, b]
  def index(a) = [:index, a]
  def count(a) = [:count, a]
  def delete(a) = [:delete, a]
  def partition(a) = [:partition, a]
  def include?(a) = [:include?, a]
  def casecmp?(a) = [:casecmp?, a]
end
def words = ["a", "b"]
def try
  yield
rescue NoMethodError => e
  e.class
end
def all(x)
  w = words
  p try { x.start_with?(w[0], w[1]) }
  p try { x.end_with?(w[1], w[0]) }
  p try { x.center(9, w[1]) }
  p try { x.tr(w[0], w[1]) }
  p try { x.sub(w[0], w[1]) }
  p try { x.index(w[1]) }
  p try { x.count(w[0]) }
  p try { x.delete(w[0]) }
  p try { x.partition(w[1]) }
  p try { x.include?(w[1]) }
  p try { x.casecmp?(w[0] + w[1]) }
end
[Own.new, "abc", "ab", :abc].each { |x| all(x) }
# an argument that a later one changes keeps the value it had
def later(x)
  w = words
  x.sub(w[0], (w[0] = "c"; w[1]))
end
[Own.new, "abc"].each { |x| p later(x) }
