# `def base.m` in a module's hook: a method of each class the module is mixed into.
module Common
  LIMIT = 10
  def self.included(base)
    puts "into #{base}"
    def base.hello(n, sep = "-", *rest, key: 1, &blk)
      hi(n)
      puts "#{name} hello#{sep}#{n} #{rest.size} #{key} #{LIMIT}"
      puts blk.call(n) if blk
    end
    def base.hi(n) = puts("hi #{n}")
    puts "done #{base}"
    def base.count_up = @n = (@n || 0) + 1
  end

  def shown = self.class.count_up
end

class A
  include Common
  hello 1
end

class B
  include Common
  def self.hi(n) = puts("B's own hi #{n}")
end

class C < B
end

A.hello(2, "+", 3, 4, key: 5) { |x| x * 2 }
B.hello 3
C.hello 4
puts A.count_up, A.count_up, B.count_up, C.count_up
puts A.new.shown
puts A.respond_to?(:hello), Common.respond_to?(:hello), A.new.respond_to?(:hello)

module Sclass
  class << self
    def included(base)
      def base.tag(x)
        tags << x
      end

      def base.tags
        @tags ||= []
      end
    end
  end
end

class D
  include Sclass
  tag :a
  tag :b
end

class E
  include Sclass
end
puts D.tags.join(","), E.tags.size

module Ext
  def self.extended(k)
    def k.from_ext = "ext of #{name}"
  end
end

class F
  extend Ext
end
puts F.from_ext

module Pre
  def self.prepended(k)
    def k.from_pre = "pre of #{name}"
  end
end

class G
  prepend Pre
end
puts G.from_pre
puts Common.constants.inspect

# a class's own list holds them, as methods of its singleton
module Listed
  def self.included(base)
    def base.first_one = 1
    def base.second_one = 2
  end
end

class HasList
  include Listed
  def self.own_one = 3
end

p HasList.singleton_methods(false).sort
p HasList.methods(false).sort

# a module the hook extends first stands behind them
module Behind
  def labels = [:behind]
end

module Ahead
  def self.included(base)
    base.extend(Behind)
    def base.labels = [:ahead] + super
  end
end

class Stacked
  include Ahead
end

p Stacked.labels

p HasList.method(:first_one).owner == HasList.singleton_class
p HasList.method(:first_one).inspect.include?("__spinel_hook_defs_")
