# A pattern that binds a boxed subject to a lambda's or a block's parameter
# that a nested block reads too: the parameter's slot keeps its type and
# cannot hold the subject, and the C used to fail to compile. Binding a local
# of another name compiles.
# spinel: reject-subclass: a pattern that binds a parameter to a value of another type
f = ->(x, y) do
  case y
  in x then p x
  end
  1.times { p x }
end
f.call("str", %w[p q])
f.call("str", true)
