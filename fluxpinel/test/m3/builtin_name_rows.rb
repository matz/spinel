# The same method name can have several receivers and argument shapes.
def ask(obj, name, *args)
  p obj.public_send(name, *args)
rescue ArgumentError, NoMethodError => e
  p e.class
end

[1, :abc, "az", Object.new].each { |obj| ask(obj, :succ) }
["abc", [1, 2], { 1 => 2 }].each do |obj|
  ask(obj, :length)
  ask(obj, :reverse)
  ask(obj, :[], 1)
  ask(obj, :[], 0, 1) unless obj.is_a?(Hash)
  ask(obj, :absent)
end
p "a".respond_to?(:reverse), 1.respond_to?(:reverse)
