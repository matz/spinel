# A send that defines lambda counts as a def of the maker.
class E
  singleton_class.send(:define_method, :lambda) { |&b| -> { } }
  lambda { private }[]
  def f = 1
end
p E.public_method_defined?(:f)
