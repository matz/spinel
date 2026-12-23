# !~ on a String, a Symbol, a Hash, an Array or a Regexp where no match can be made raises as =~ does.
def say
  p yield
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
class Plain; end

s = "a"
say { s !~ 1 }
say { s !~ 2.5 }
say { s !~ :a }
say { s !~ [1] }
say { s !~ Plain.new }
say { s !~ nil }
say { s !~ "a" }
say { :a !~ 1 }
say { :a !~ :a }
say { :a !~ "a" }
say { :a !~ nil }
say { "abc" !~ /b/ }

h = {}
say { h !~ /a/ }
say { {a: 1} !~ /a/ }
say { {} !~ 1 }
say { [] !~ 1 }
say { [1] !~ /a/ }

say { /a/ !~ /b/ }
say { /a/ !~ "a" }
x = [/a/, 1][0]
say { x !~ /b/ }
say { x =~ /b/ }

# a boxed receiver with an operand that is no Regexp
["a", :a].each do |v|
  say { v !~ 1 }
  say { v =~ 1 }
  say { v !~ "a" }
  say { v !~ nil }
  say { v !~ Plain.new }
end

# a boxed operand
y = [1, "a"][0]
say { "a" !~ y }
say { 1 !~ /a/ }

# a String operand from a call: the call runs ahead of the raise
def given
  puts "given"
  "a"
end
say { s !~ given }
say { s =~ given }

# the other Range kinds as operands
say { "a" !~ ("a".."z") }
say { "a" !~ (1.0..2.0) }
say { :a !~ ("a".."z") }
say { :a !~ (1.0..2.0) }
