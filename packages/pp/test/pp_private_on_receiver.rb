# An explicit call to private Kernel#pp invokes method_missing.
require "pp"

class Builder
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(_name, _all = false) = true
end

p Builder.new.pp
p Builder.new.pp("text", 1)

begin
  5.pp
rescue NoMethodError => e
  p e.class, e.name
end

p Kernel.pp("s"), Kernel.pp(1, 2)
5.send(:pp, [7])
p 5.respond_to?(:pp), 5.respond_to?(:pp, true), Kernel.respond_to?(:pp)
[1, "two"].each(&method(:pp))

class Shown
  def show = pp(:inside)
end
p Shown.new.show
