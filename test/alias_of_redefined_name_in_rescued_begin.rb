# In a begin with a rescue, an alias takes the method the name has when the alias runs, not the def's
class Redefined
  begin
    def n = 1
    define_method(:n) { 2 }
    alias m n
  rescue ArgumentError
  end
end
p Redefined.new.m
class Reader
  def initialize = @n = 5
  begin
    def n = 1
    attr_accessor :n
    alias m n
  rescue ArgumentError
  end
end
p Reader.new.m
# with other names made in between, and values frozen elsewhere
class Between
  begin
    LIMIT = Integer("3")
    def n = 1
    def other = 5
    X = 4
    alias m n
    alias_method :o, :other
  rescue ArgumentError
  end
end
p Between.new.m, Between.new.o
def seal(k) = k.freeze
name = "x"
name.freeze
p seal("s")
# values frozen from a constant, an instance variable and a builtin's answer
LABEL = "label"
LABEL.freeze
class Keeps
  def initialize(list)
    @list = ["a"]
    @list.freeze
    list.map(&:to_s).freeze
  end
  begin
    Integer("3")
    def n = @list
    alias m n
  rescue ArgumentError
  end
end
p Keeps.new([1]).m
