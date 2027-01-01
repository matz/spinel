# `lazy` on an Array that may be nil raises NoMethodError where it is nil.
def t
  p yield
rescue NoMethodError => e
  puts e.message
end

v = ARGV.size > 0 ? [] : nil
t { v.lazy.to_a }
t { v.lazy.map { |x| x }.first(1) }

def mixed(f) = f ? [nil, 1, "a"] : nil
t { mixed(false).lazy.to_a }
t { mixed(true).lazy.to_a }
t { mixed(false).lazy.select { |x| x }.map(&:to_s).to_a }
t { mixed(true).lazy.select { |x| x }.map(&:to_s).to_a }
t { mixed(false)&.lazy&.to_a }

def empty(f) = f ? [] : nil
t { empty(false).lazy.to_a }
t { empty(true).lazy.to_a }
t { (empty(false) || [2]).lazy.to_a }

class Box
  attr_accessor :items
  def evens = items.lazy.select(&:even?).first(1)
end
box = Box.new
t { box.evens }
box.items = [1, 2]
t { box.evens }
