# A copy runs the initialize_copy its class has when the copy is made, where a
# module brings it: before the module's def, across a redefinition of it, past
# its removal, and with a subclass's own or a second module's on top.
def copies(*os) = os.map { |o| o.dup }.map { |o| o.n }
def both(o) = p(copies(o), o.dup.n, o.clone.n)

module Outer
  class Inside
    include Outer
    attr_reader :n
    def initialize = @n = 1
  end
  p copies(Inside.new)
  def initialize_copy(_o) = @n = 9
end
p copies(Outer::Inside.new)

module Redefined
  def initialize_copy(_o) = @n = 2
end
class First
  include Redefined
  attr_reader :n
  def initialize = @n = 1
end
both First.new
module Redefined
  def initialize_copy(_o) = @n = 3
end
both First.new

module Removed
  def initialize_copy(_o) = @n = 4
end
class Second
  include Removed
  attr_reader :n
  def initialize = @n = 1
end
both Second.new
module Removed
  remove_method :initialize_copy
end
both Second.new

module Shared
  def initialize_copy(_o) = @n = 5
end
class Base
  include Shared
  attr_reader :n
  def initialize = @n = 1
end
class Sub < Base; end
p copies(Sub.new, Base.new)
class Sub
  def initialize_copy(_o) = @n = 6
end
p copies(Sub.new, Base.new)

module Second2
  def initialize_copy(_o) = @n = 7
end
class Base
  include Second2
end
p copies(Sub.new, Base.new)
