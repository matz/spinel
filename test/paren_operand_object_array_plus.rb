# A method's Array of objects passed in parentheses, as the operand of
# Array#+ on a boxed Array, is used as the parentheses are: the method
# keeps the Array the operand needs, as it does without them.
class Item
end
def list = [Item.new]
p ([Item.new] + (list)).size
p ([Item.new] + ((list))).size
x = (list)
p x.size
(list)
p [Item.new, Item.new].concat((list)).size
p ([Item.new] + (list)).map { |i| i.class }
