# `defined?(x.m)` looks the method up, and asks no respond_to? of the
# program's own, whatever it answers.
module Rails
  def self.respond_to?(name, include_all = false) = true
end

class Builder
  def self.make = define_method(:hi) { :hi }
end
Builder.make

p(defined?(Rails.root) ? Rails.root : :fallback)
p defined?(Rails.root), defined?(Rails.name)

class Yes
  def respond_to?(name, include_all = false) = true
  def here = 1
  def inside = [defined?(self.gone), defined?(self.here)]
end
class No
  def respond_to?(name, include_all = false) = false
  def here = 1
end
class Missing
  def respond_to?(name, include_all = false) = true
  def respond_to_missing?(name, include_all) = name == :made_up
  def method_missing(name) = name
end
class Blank < BasicObject
  def respond_to?(name) = true
  def here = 1
end

yes = Yes.new
p defined?(yes.gone), defined?(yes.here), yes.inside
no = No.new
p defined?(no.gone), defined?(no.here)
missing = Missing.new
p defined?(missing.made_up), defined?(missing.gone)
blank = Blank.new
p defined?(blank.gone), defined?(blank.here)
[Yes.new, No.new, 3].each { |x| p defined?(x.here), defined?(x.gone) }

# an object below BasicObject has no respond_to? to ask
class Bare < BasicObject
  def here = 1
end
bare = Bare.new
p defined?(bare.freeze), defined?(bare.here), defined?(bare.equal?)
maybe = Bare.new
maybe = nil if ARGV.size > 99
p defined?(maybe.nil?), defined?(maybe.here), defined?(maybe.inspect)
