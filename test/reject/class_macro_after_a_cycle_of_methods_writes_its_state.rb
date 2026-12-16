# A class-body macro reads state (`if @on`) that a method run in the class
# body before it writes through a cycle of methods: go -> z(9) -> y(1) ->
# Post.off!, where y calls z and, through r and V.a, itself. U.r(0) is
# asked first (r -> V.a -> y -> z -> y), and is needed here: z's answer in
# it must not rest on y's first guess (nothing), or z is kept as a method
# that writes nothing and go as one too. CRuby defines no title. Refused.
module Macros
  def attribute(name)
    define_method(name) { "#{name}!" } if @on
  end
  def on! = @on = true
end
module U
  def self.r(n) = n > 0 ? V.a(n - 1) : 0
  def self.y(n)
    Post.off! if n == 1
    z(n) if n == 2
    n > 3 ? r(n) : 0
  end
  def self.z(n) = n == 9 ? y(1) : 0
end
U.r(0)
class Post
  extend Macros
  def self.off! = @on = false
  def self.go = U.z(9)
  on!
  go
  attribute :title
end
module V
  def self.a(n) = U.y(n)
end
p Post.instance_methods(false)
