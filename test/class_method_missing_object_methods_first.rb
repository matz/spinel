# A class or module with its own `def self.method_missing` still answers
# the public methods the program gives Object, Kernel or a module included
# in Object, as CRuby's lookup finds them before the hook. A private one,
# or one that undef_method or remove_method took away, reaches the hook.
module Kernel; def kern = "kern"; end
module Helper; def hh = "hh"; end
class Object
  include Helper
  def blorp = "obj-blorp"
  def with_arg(x) = "obj-#{x}"
  private def privm = "priv"
end
def topf = "top"

module M
  def self.method_missing(n, *a) = "mm:#{n}"
end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
class Sub < K; end

puts M.kern
puts K.blorp
puts K.hh
puts Sub.with_arg(4)
p [1, 2].map { |i| M.with_arg(i) }
puts K.topf
puts K.privm
puts K.nope

p K.late
class Object; def late = "late"; end
p K.late
class Object; undef_method :late; end
p K.late

class Object; def rm1 = "rm1"; end
p K.rm1
class Object; remove_method :rm1; end
p K.rm1

class J
  def self.arm; def self.method_missing(n, *a) = "cmm:#{n}"; end
end
J.arm
class Object; def zed = "zed"; end
p J.zed
p J.bar

module Kernel; def kk = "kk"; end
p J.kk
module Kernel; undef_method :kk; end
p J.kk
# A private method the lookup meets ahead of Object ends the lookup, and the
# call goes to the hook: the class's own private singleton method, or a
# private method of Module (included).
class Object; def shadowed = "object"; def included(*) = "obj-included"; end
class PrivSelf
  def self.method_missing(n, *a) = "mm:#{n}"
  class << self
    private def shadowed = "priv"
  end
end
puts PrivSelf.shadowed
class PrivWord
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.shadowed = "priv"
  private_class_method :shadowed
end
puts PrivWord.shadowed
puts PrivWord.included(1)
# A private_class_method word on an inherited Object method, and a private
# Object method in front of a BasicObject one, end the lookup too.
class Object; def worded = "object"; end
class WordOnly
  def self.method_missing(n, *a) = "mm:#{n}"
  private_class_method :worded
end
puts WordOnly.worded
class BasicObject; def behind = "basic"; end
class Object; private def behind = "object"; end
puts PrivSelf.behind
# A private Kernel builtin stays missing to the caller, even when some class
# of the program defines a method of that name.
class SleepUser; def sleep(*) = 0; end
puts PrivSelf.sleep(0)
# An undef_method in a Module reopening stops the lookup ahead of Object, and
# a private method of a module included in Object hides Kernel's public one.
class Object; def mod_gone = "object"; end
class Module; undef_method :mod_gone; end
puts PrivSelf.mod_gone
module Kernel; def hidden = "kernel"; end
module HideIt; private def hidden = "hide"; end
class Object; include HideIt; end
puts PrivSelf.hidden
# A private method of a module that no builtin mixes in stands on no lookup
# path, and a Module undef stops a module's lookup too.
class Object; def off_path = "object"; end
module OffPathHolder; private def off_path = "holder"; end
puts PrivSelf.off_path
class Object; def mod_bar = "object"; end
class Module; undef_method :mod_bar; end
module ModRecv; def self.method_missing(n, *a) = "mm:#{n}"; end
puts ModRecv.mod_bar
# An Object def that may not run leaves the call to the hook on the run
# where it did not.
if ARGV.size > 0
  class Object; def maybe_token = "object"; end
end
puts PrivSelf.maybe_token
