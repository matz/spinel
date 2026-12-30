class Parent
  INHERITED = 1
end
class Child < Parent
  OWN = 2
end

%w[OWN INHERITED MISSING String].each do |name|
  p Child.const_defined?(name, false)
  p Child.const_defined?(name, true)
  [false, true].each { |inherit| p Child.const_defined?(name, inherit) }
end
%w[DIG String NOTHING].each do |name|
  p Float.const_defined?(name, true)
  p Float.const_defined?(name, false)
end
