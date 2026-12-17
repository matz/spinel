# `def run(...) = super(...)` whose superclass is found through a module
# included under a run-time condition: a call passing fewer arguments than
# the superclass method's parameters leaves its optional one to its default.
module Lib
  class Base
    def run(x, y = 1) = [:lib, x, y]
    def two(a, b = :b, c = :c) = [a, b, c]
  end
end
module N
  include Lib if ARGV.size < 100
  class C < Base
    def run(...) = super(...)
    def two(...) = super(...)
  end
end
p N::C.new.run(4)
p N::C.new.run(4, 5)
p N::C.new.two(1)
p N::C.new.two(1, 2)
