# A builtin's method redefined in a class body inside a plain begin, after a
# call of a method that uses it: the call runs the builtin, even where the
# class body also calls a method of the program's that may run code.
def text = "a".upcase
def items = [].concat([1])
def size_of(a) = a.size
p text, items, size_of([1, 2])
begin
  class String
    items { |q| q } if ARGV.size > 99
    def upcase = "Z"
  end
ensure
  p :ensured
end
begin
  class Array
    def size = 99
  end
end
p text, size_of([1, 2])
