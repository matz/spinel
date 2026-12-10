# A `class << D` in a method body defines D's class method k when the method
# runs, and not before: prints "false", "nil", then "true".
D = Data.define(:v)
def setup
  class << D
    def k = :mk
  end
end
p D.respond_to?(:k), defined?(D.k)
setup
p D.respond_to?(:k)
