# A program that calls to_hash with arguments, or takes it as a Method, gets
# method_missing's answer and owner: no def is written for the class.
class MM
  def method_missing(n, *a) = n == :to_hash ? {mm: a.size} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
class Su < MM; def zork = 1; end
p MM.new.to_hash(1)
p MM.new.to_hash
p Su.new.to_hash(1, 2)
p Su.new.method(:to_hash).owner
p MM.new.respond_to?(:to_hash)
