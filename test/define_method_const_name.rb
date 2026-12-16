# define_method with a name a constant holds, and a loop over a constant
# table, where the constant is another body's or another file's: one of the
# module around the class, of the top level, of a file required ahead, or
# one a path names.
require_relative "define_method_const_name/names"
DMCN_EARLY = [:e1, :e2]
DMCN_EARLY_ONE = :eone
require_relative "define_method_const_name/late"
DMCN_NAME = :hello
DMCN_SNAME = "world"
DMCN_N = 3
module DmcnOuter
  KEYS = %w[k1 k2].freeze
  SUFFIX = "sfx".freeze
  class Foo
    OWN = :own
    define_method(OWN) { 0 }
    define_method(DMCN_NAME) { "hello!" }
    define_method(DMCN_SNAME) { |x| x + 1 }
    define_method("#{DMCN_NAME}_#{DMCN_SNAME}") { 3 }
    define_method(:"pre_#{DMCN_NAME}_#{DMCN_N}") { 4 }
    define_method(DMCN_LIB_KEY) { 5 }
    define_method(DmcnLib::PREFIX) { 6 }
    define_method(DmcnLib::Inner::DEEP) { 7 }
    KEYS.each { |k| define_method("#{k}_#{SUFFIX}") { k } }
    KEYS.each_with_index { |k, i| define_method("#{k}_i") { i * 10 } }
    DMCN_LIB_NAMES.each do |n|
      define_method(n) { n }
      define_method("#{n}?") { true }
    end
    DmcnLib::FIELDS.each do |k, v|
      define_method(k) { v }
      define_method("#{k}=") { |x| x * v }
    end
    [:p, :q].each_with_index { |n, i| define_method("j_#{n}") { i } }
    %w[x y].each_with_index do |n, i|
      define_method("#{n}#{i}") { n * (i + 2) }
    end
  end
  # a reopening reads the module's constants too
  class Foo
    def self.keys = KEYS
    define_method("#{SUFFIX}_again") { SUFFIX }
  end
end
f = DmcnOuter::Foo.new
p f.own, f.hello, f.world(1), f.hello_world, f.pre_hello_3, f.libkey, f.pf, f.deep
p f.k1_sfx, f.k2_sfx, f.k1_i, f.k2_i, f.la, f.lb, f.la?, f.lb?
p f.width, f.height, (f.width = 5), f.send(:height=, 2), f.j_p, f.j_q, f.x0, f.y1
p f.sfx_again, DmcnOuter::Foo.keys
l = DmcnLate.new
p l.e1, l.e2, l.eone
p DmcnOuter::Foo.instance_methods(false).sort
p DmcnLate.instance_methods(false).sort
