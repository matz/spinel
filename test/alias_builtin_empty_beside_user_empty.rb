# An alias of the builtin empty? runs the builtin, also when a class of the
# program defines an empty? that returns no boolean.
class Object
  def blank? = respond_to?(:empty?) ? !!empty? : false
end

class Array
  alias_method :blank?, :empty?

  def present? = !empty?
end

class Hash
  alias blank? empty?
end

class String
  alias_method :void?, :empty?
end

class Count
  def empty? = 0
end

class Label
  def empty? = "no"
end

p Count.new.empty?, Label.new.empty?
p Count.new.blank?, Label.new.blank?
p [].blank?, [1].blank?, {}.blank?, { a: 1 }.blank?
p "".void?, "a".void?
p [].present?, [1].present?
r = [[], [1]].map { |a| a.blank? }
p r
