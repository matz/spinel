# Object.const_get with a run-time name returns the top-level builtin class
# where Object is reopened, and where the calling module has a constant of
# the same name.
class Object
  def marker = :m
end
module M
  Time = 123
  class Array
  end
  def self.lookup(name) = Object.const_get(name)
end
p M.lookup(ARGV[0] || "ArgumentError")
p M.lookup(ARGV[0] || "Time")
p M.lookup(ARGV[0] || "Array"), M::Array, M::Time
p M.lookup(ARGV[0] || "String").new("x").marker
