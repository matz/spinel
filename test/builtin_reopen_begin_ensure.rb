def text = "a".upcase
def items = [].concat([1])

p text, items
begin
  class String
    def upcase = "Z"
  end
  class Array
    def concat(x) = [2]
  end
ensure
  nil
end
p text, items
