# The file that bin/mixin.rb loads: the interpreter runs it.
module Emphasis
  def em(text) = "<em>#{text}</em>"
end

module Loud
  def bold(text) = super.upcase
end

# the module of the compiled part, which the compiled part gave
p Page.new.bold("x")
# a module of this file
Page.helpers(Emphasis)
p Page.new.em("y")
p Page.new.bold(Page.new.em("z"))
# a prepend: the method of the module calls the compiled one with super
Page.first(Loud)
p Page.new.bold("x")
p Page.new.title
p Base.new.title
p [Page.include?(Emphasis), Page.include?(Format), Page.include?(Loud), Base.include?(Emphasis)]
p [Page.new.is_a?(Emphasis), Page.new.is_a?(Format)]
p Page.ancestors.first(5)
