# to_enum / enum_for with an explicit receiver naming a method the program
# adds to Array or String, or to a class of its own, with or without a size
# block and whether or not the method yields.

class Array
  def pick! = yield(first)
  def none! = []
end

class String
  def pick! = yield(self)
end

class K
  def foo = yield(2)
  def bar = 7
end

p [1, 2, 3].to_enum(:pick!).to_a
p [1, 2, 3].enum_for(:pick!).to_a
p [1, 2, 3].to_enum(:pick!) { 3 }.size
p [1, 2, 3].to_enum(:none!).size
p [1, 2, 3].to_enum(:none!).to_a
p "ab".to_enum(:pick!).to_a
p K.new.to_enum(:foo).to_a
p K.new.to_enum(:foo) { 3 }.size
p K.new.to_enum(:bar).size
