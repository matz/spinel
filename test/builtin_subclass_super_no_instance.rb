# An Array, Hash or String subclass whose method calls super, never instantiated
class AI < Array
  def any?(*c)
    super
  end
  def first(*c) = super
end
class AH < Hash
  def any?(*c) = super
end
class AS < String
  def upcase = super
end
p 1
p AI.new.any? if ARGV.size > 99
