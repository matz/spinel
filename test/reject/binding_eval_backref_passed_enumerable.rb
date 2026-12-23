# spinel: reject-unsupported: unsupported call
# a method that makes a block passes its own on to the program's each_with_index, by a listed builtin's name
class List
  include Enumerable
  def each = yield(1)
end
def m(&b)
  k = proc { 1 }
  List.new.each_with_index(&b)
end
m { 1 }
p proc { 1 }.binding.eval("proc { |v| $~ = v }")
