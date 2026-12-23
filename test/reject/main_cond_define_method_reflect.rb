$on = [1].first == 1
if $on
  define_method(:y1) { |x| x }
end
p Object.public_method_defined?(:y1)
p Object.new.respond_to?(:y1)
p Object.instance_methods.include?(:y1)
