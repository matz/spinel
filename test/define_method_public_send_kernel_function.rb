# public_send calls public methods only, and in the block of a define_method
# or define_singleton_method too: a Kernel function (puts, raise, sleep,
# Integer, p, exit) is private, so public_send of one on self raises.
module Shared
  define_method(:shared) { public_send(:puts, "x") }
end
module Tool
  define_singleton_method(:go) { public_send(:puts, "x") }
end
class Box
  include Shared
  define_method(:out) { public_send(:puts, "x") }
  define_method(:slf) { self.public_send(:p, 1) }
  define_method(:err) { public_send(:raise, "boom") }
  define_method(:nap) { [1].map { public_send(:sleep, 0) } }
  define_method(:int) { public_send(:Integer, "3") }
  define_method(:bye) { public_send(:exit, 3) }
  %w[a b].each { |n| define_method(n) { public_send(:format, n) } }
  define_singleton_method(:out) { public_send(:puts, "x") }
  class << self
    define_method(:slf) { self.public_send(:rand, 1) }
  end
end
class Sub < Box; end
# neither a method of the name elsewhere nor a builtin ahead that has none
# changes that
class Printer; def puts(line) = line; end
class Failure < StandardError
  define_method(:out) { public_send(:puts, "x") }
end
class List < Array
  include Comparable
  define_method(:out) { public_send(:puts, "x") }
end
Pair = Struct.new(:a)
class Pair
  define_method(:out) { public_send(:puts, "x") }
end
class Late; end
Late.class_eval { define_method(:out) { public_send(:print, "x") } }
one = Object.new
one.define_singleton_method(:out) { public_send(:puts, "x") }

box = Box.new
[-> { box.out }, -> { box.slf }, -> { box.err }, -> { box.nap }, -> { box.int },
 -> { box.bye }, -> { box.a }, -> { box.b }, -> { box.shared }, -> { Sub.new.out },
 -> { Box.out }, -> { Box.slf }, -> { Late.new.out }, -> { Tool.go },
 -> { Failure.new.out }, -> { List.new.out }, -> { Pair.new(1).out }].each do |f|
  p f.call
rescue NoMethodError => e
  p [e.name, e.message]
end
begin
  one.out
rescue NoMethodError => e
  p e.name
end
