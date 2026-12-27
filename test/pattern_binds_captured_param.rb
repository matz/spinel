# A pattern that binds a boxed subject to a lambda's parameter that a nested
# block reads too: the parameter holds the subject after it.
f = ->(x, y) do
  case y
  in x then p x
  end
  1.times { p x }
end
f.call("str", %w[p q])
f.call("str", true)
