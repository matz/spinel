require_relative 'typed_errors'

class Plain; end
def tried
  p yield
rescue TypeError => e
  puts e.message
end

T = CextTypedErrors
[T::Box.new, T::Special.new, T::Lid.new, Plain.new, 1, 2.5, "s", :s, nil, true, false, [1], Plain].each do |value|
  tried { T.get(value) }
  tried { T.special(value) }
end
