# A singleton def on a frozen object raises FrozenError; class << nil and
# def nil.x define a method of NilClass.
class Pp; def initialize = @a = 1; end
def try = (yield rescue puts "#{$!.class}: #{$!.message.sub(/0x\h+/, "XX")}")
o = Pp.new.freeze
try { def o.x = 1 }
try { class << o; def y = 1; end }
try { o.define_singleton_method(:z) { 1 } }
try { class << o; self; end.then { puts "open" } }
p o.singleton_methods
n = nil
class << n
  def shout = "nil!"
  p self
end
p nil.shout, nil.singleton_class
def n.other = :other
p nil.other, NilClass.instance_methods(false).include?(:shout)
class << true; def yes = self; end
p true.yes, false.respond_to?(:yes), false.singleton_class
try { 1.singleton_class }
try { class << :a; end }

# with no block the ArgumentError comes first, and an unfrozen Regexp or a name takes a method
try { o.define_singleton_method(:z) }
re = Regexp.new("a")
def re.x = 1
sy = :a.to_s
def sy.x = 2
def ARGF.x = 3
p re.x, sy.x, ARGF.x, /a/.dup.define_singleton_method(:y) { 1 }
try { def (1..2).x = 1 }

# each way to define a singleton method, on values that are not frozen in CRuby
extra = Module.new { def extra = :extra }
[ARGF, ENV, TOPLEVEL_BINDING.receiver, $stdout, :abc.to_s, Regexp.new("a"), Object.new].each do |v|
  def v.s1 = 1
  class << v; def s2 = 2; end
  v.define_singleton_method(:s3) { 3 }
  v.singleton_class.define_method(:s4) { 4 }
  v.instance_eval { def s5 = 5 }
  v.singleton_class.class_eval { def s6 = 6 }
  v.extend(extra) unless v.is_a?(String) || v.is_a?(Regexp)
  p [v.s1, v.s2, v.s3, v.s4, v.s5, v.s6]
end
[Object.new.freeze, [1].freeze].each do |v|
  try { v.singleton_class.define_method(:s4) { 4 } }
  try { class << v; def s2 = 2; end }
end
