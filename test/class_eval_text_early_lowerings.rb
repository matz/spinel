# The load walk inserts these strings after the initial lowerings have run.
class Late
  class_eval 'def trace = $@'
  class_eval 'attr :value, true'
  class_eval 'attr :label, false'
  class_eval 'define_method(:pair) { [_1, _2] }'
  class_eval 'define_method(:sum, proc { _1 + _2 })'
  class_eval 'send(:define_method, :take) { it }'
  class_eval 'define_singleton_method(:second) { _2 }'
end

obj = Late.new
obj.value = 42
p obj.value, obj.respond_to?(:label), obj.respond_to?(:label=)
p obj.pair(2, 3), obj.sum(3, 5), obj.take(5), Late.second(6, 7)
p obj.method(:pair).parameters, obj.method(:take).parameters
p obj.trace
begin
  raise "boom"
rescue => e
  p obj.trace.equal?(e.backtrace)
end
p obj.trace
