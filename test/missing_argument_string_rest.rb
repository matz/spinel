# String rest parameter receiving an unresolved missing-method call.
def collect_strs(*xs)
  yield xs
end

def missing_rest_arg
  collect_strs(1.no_such_method_xyz) { |xs| xs.length }
rescue NoMethodError => error
  error.name
end

p collect_strs(+"ok") { |xs| xs.length }
p missing_rest_arg
