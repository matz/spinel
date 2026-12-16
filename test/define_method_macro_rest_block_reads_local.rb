# A class method a class body calls that defines a method by
# define_method with a block taking rest, keyword-rest or block
# parameters, which reads a local of the class method, answers the
# local's value for each call, as a block of no parameters does.
module Maker
  def make(name)
    text = "@" + name.to_s
    define_method(name) { |*args| [text, args] }
  end

  def make_kw(name)
    text = "kw_" + name.to_s
    define_method(name) { |**kw| [text, kw] }
  end

  def make_blk(name)
    text = name.to_s.upcase
    define_method(name) { |&blk| blk ? blk.call(text) : text }
  end

  def make_single(name)
    text = "self." + name.to_s
    define_singleton_method(name) { |*args| [text, args.size] }
  end
end

class Box
  extend Maker
  make :foo
  make :bar
  make_kw :baz
  make_blk :qux
  make_single :quux
  local = 5
  define_method(:own) { |*args| local + args.size }
end

b = Box.new
p b.foo, b.bar(1), b.baz(k: 1), b.qux, b.qux { |t| t + "!" }
p Box.quux(1, 2), b.own(1, 2)
