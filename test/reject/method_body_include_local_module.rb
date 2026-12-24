# An include in a method body of a module that a local holds is refused:
# the ancestor chain is baked at compile time, so the module must be named
# by a constant. It compiled to a statement that did nothing before: the
# class kept its ancestors, the `included` hook did not run, and each method
# of the module raised NoMethodError. A condition on the statement does not
# change the refusal (`guarded`).
module Html
  def em(text) = "<em>#{text}</em>"
  def self.included(base) = puts("included in #{base}")
end
module Wide
  def wide = true
end
class App
  def self.helpers(*mods) = include(*mods)
  def self.one(mod) = prepend(mod)
  def self.guarded(*mods)
    include(*mods) if mods.any?
  end
end
App.helpers(Html)
App.one(Wide)
App.guarded
p App.ancestors.include?(Html), App.new.em("x"), App.new.wide
