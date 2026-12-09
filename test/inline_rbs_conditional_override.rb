# A subclass made under a condition overrides a method with another
# signature, and the methods that call it: no call hands either signature
# the other's value.
class Table
  def initialize(h) = @h = h
  #: (String, Integer) -> Integer
  def write(name, v)
    store(name, v)
    v
  end
  #: (String) -> Integer?
  def get(name) = @h[name]
  #: (Array[Integer]) -> Integer
  def total(list) = list.sum
  def run = total([1, 2])
  private
    #: (String, Integer) -> Integer
    def store(name, v)
      @h[name] = v
    end
end
if ARGV.empty?
  class Row < Table
    #: (String, Integer) -> Integer
    def write(name, v)
      store(0, v)
      v
    end
    #: (String) -> Integer?
    def get(name) = @row
    #: (Hash[String, Integer]) -> Integer
    def total(hash) = hash.size
    def run = total({ "a" => 1 })
    private
      #: (Integer, Integer) -> Integer
      def store(index, v)
        @row = index + v
      end
  end
end
t = Table.new({ "a" => 1 })
t.write("b", 2)
p t.get("b"), t.run
r = Row.new({ "a" => 1 })
r.write("a", 5)
p r.get("a"), r.run
