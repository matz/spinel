# A list of methods (public_methods(false), private_methods(false),
# singleton_methods, methods(flag)) on a boxed receiver, beside a class of
# the program that defines the name itself (delegate.rb's Delegator defines
# public_methods and its kin): that class's own method answers for its
# instances, and every other object answers the builtin list, as it does
# where no class defines the name.
class Wrapper
  def initialize(obj) = @obj = obj
  def public_methods(all = true) = @obj.public_methods(all) | super
  def private_methods(all = true) = super
  def singleton_methods(all = true) = [:wrapped] + super
  def methods(all = true) = super
end

class Handler
  def render_template(event) = "render #{event}"
  def sql(event) = "sql #{event}"
  private def helper = nil
end

class Other
  def other = 1
end

def own_public(x) = x.public_methods(false).sort
def own_private(x) = x.private_methods(false).sort
def singletons(x) = x.singleton_methods.sort
def by_flag(x, flag) = x.methods(flag).sort

objs = [Handler.new, Other.new, Wrapper.new(Handler.new)]
objs.each { |o| p own_public(o).include?(:render_template) }
objs.each { |o| p own_private(o).include?(:helper) }
objs.each { |o| p singletons(o) }
objs.each { |o| p by_flag(o, false) }
p own_public(Handler.new)
p own_public(Other.new)
