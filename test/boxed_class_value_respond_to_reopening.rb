# One boxed reader sees each builtin acquire its own class method.
def query(items)
  items.map { |c| c.respond_to?(:from_value) }
end
items = [String, Array, 1, nil]
p query(items)
class String
  def self.from_value = :str
end
p query(items)
class Array
  def self.from_value = :arr
end
p query(items)
