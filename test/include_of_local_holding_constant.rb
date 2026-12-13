# A mixin whose module a local holds, written once from a constant just ahead
# of it: the local names that module as the constant does
module Navigation
  def nav = :nav
end

module Shortcuts
  def short = :short
end

module Links
  def self.included(base)
    base.class_eval do
      # (Action View's UrlHelper keeps the constant out of the include's own
      # argument, so a documentation tool does not take it for a dependency)
      navigation = Navigation
      base.include navigation
    end
  end

  def link = :link
end

class View
  include Links
end

class Page
  shortcuts = Shortcuts
  include shortcuts
  extended = Navigation
  extend extended
end

# (two locals in one include, and a def of the class writing a local of the
# same name, which is its own)
class Both
  short = Shortcuts
  nav = Navigation
  include short, nav

  def note
    short = :mine
    short
  end
end

v = View.new
p v.link
p v.nav
p View.include?(Navigation)
p Page.new.short
p Page.nav
p Page.include?(Shortcuts)
b = Both.new
p [b.short, b.nav, b.note]
p Both.ancestors.take(3)
