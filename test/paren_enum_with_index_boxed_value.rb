# with_index on an Enumerator a sequence answers, `(f; a.each)`: the walk
# reads its values boxed, as for one held in a variable, where the block's
# `<<` typed the value an Array and the String read as one faulted.
h = { k: +"e", j: +"f" }
(1; h.each_value).with_index { |q, i| q << i.to_s; p q }
s = +"a"
(1; [s].each).with_index { |q, i| q << i.to_s }
p s
