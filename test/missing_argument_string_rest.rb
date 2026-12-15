# String rest parameter receiving an unresolved missing-method call.
def collect_strs(*xs)
  yield xs
end

def missing_rest_arg
  collect_strs(+"ok") { |xs| xs.length }
  collect_strs(1.no_such_method_xyz) { |xs| xs.length }
rescue NoMethodError
  :no_method
end

p missing_rest_arg
