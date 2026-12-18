# A send of a literal name with a block of two parameters spreads the value
# the method yields across them, as the call written out does.
p [7, 8].__send__(:then) { |tok, val| [tok, val] }
p [7, 8].send(:yield_self) { |tok, val| [tok, val] }
p [7, 8].public_send(:then) { |a, b| a + b }
p [7, 8].__send__(:tap) { |tok, val| p [tok, val] }
p [[1, 2], [3, 4]].__send__(:each) { |a, b| p a + b }
p({ k: 1 }.send(:each) { |k, v| p [k, v] })
p "ab".__send__(:then) { |a, b| [a, b] }
