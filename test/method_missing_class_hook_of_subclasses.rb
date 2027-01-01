# one class-side hook, of a superclass and of subclasses made after it, asked by calls that may run ahead of its def
# and by calls that always run after a subclass was made
class Item
  def method_missing(n, *a) = "item #{n} #{a}"
end
module Load
  def self.early(k) = (k.zork(0) rescue "none")
end
class Base
  puts Load.early(3)
  def self.method_missing(n, *a) = "#{name} #{n} #{a}"
end
class One < Base; end
class Two < Base
  def self.go(k)
    k.zork(1)
  rescue NoMethodError => e
    "none: #{e.message}"
  end
end
class Three < Two; end
class Plain; end
values = [Base, One, Two, Three, Plain, Item.new, 3]
values.each { |k| puts Two.go(k) }
values.each { |k| puts Load.early(k) }
