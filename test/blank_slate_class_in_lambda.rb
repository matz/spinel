# A BasicObject subclass written in a lambda's body lacks Kernel's methods as
# one written at the top does, wherever a value of it is held.
make = -> {
  class Bare < BasicObject
    def ok = 1
  end
  class Sub < Bare
    def more = 2
  end
  class WithKernel < BasicObject
    include ::Kernel
    def ok = 3
  end
  class Err < StandardError
    def ok = 4
  end
  [Bare.new, Sub.new, WithKernel.new, Err.new("e"), 5]
}
def ask
  yield
rescue NoMethodError
  :none
end
make.call.each_with_index do |v, i|
  p [i, ask { v.to_s.class }, ask { v.nil? }, ask { v.is_a?(Integer) }, ask { v.respond_to?(:ok) }]
end
pr = proc {
  class Late < ::BasicObject
    def ok = 1
  end
  x = [Late.new, 3]
  p x.map { |v| ask { v.to_s } }
}
pr.call
