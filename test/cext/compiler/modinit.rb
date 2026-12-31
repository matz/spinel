module Outer
  module Inner; end
end
module Outer::Deep; end
class Deep; end

require_relative "modinit"
class First
  include Outer::Inner
end
class Second
  include Outer::Deep
end
p Outer.answer, First.new.answer, Second.new.answer
p Outer.class, Outer::Inner.class, Outer::Deep.class, Deep.class
p Deep.new.value
