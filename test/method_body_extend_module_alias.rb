# `extend M` in a class method brings M's aliases with its methods.
module MbemaM
  def one(a, b = 2, *r, k: 0) = "M.#{__callee__} #{a} #{b} #{r} #{k}"
  alias two one
  alias_method :three, :two
end

class MbemaFoo
  def self.go!
    extend MbemaM
    self
  end
end

# the class's own method stays in front; the alias keeps the module's body
class MbemaOwn
  def self.one(*) = "own one"
  def self.go! = extend(MbemaM)
end

class MbemaOwnAlias
  def self.two(*) = "own two"
  def self.go! = extend(MbemaM)
end

# (a class-body extend of the same module beside them)
class MbemaBody
  extend MbemaM
end

p MbemaFoo.respond_to?(:two), MbemaFoo.respond_to?(:three)
begin
  MbemaFoo.two(1)
rescue NoMethodError
  puts "NoMethodError"
end
MbemaFoo.go!
p MbemaFoo.respond_to?(:two), MbemaFoo.respond_to?(:three)
puts MbemaFoo.one(1), MbemaFoo.two(1, 3), MbemaFoo.three(1, 3, 4, k: 5)
MbemaFoo.go!
puts MbemaFoo.two(6)

puts MbemaOwn.one(1)
MbemaOwn.go!
puts MbemaOwn.one(1), MbemaOwn.two(1)

puts MbemaOwnAlias.two(1)
MbemaOwnAlias.go!
puts MbemaOwnAlias.one(1), MbemaOwnAlias.two(1), MbemaOwnAlias.three(1)

puts MbemaBody.one(1)
