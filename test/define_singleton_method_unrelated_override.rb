# A define_singleton_method of the program's own that the call cannot reach
# (another class's class method, an unrelated class's instance method, a
# module nothing extends, another class extends or the class extends only
# after the call, one defined only after the call, a name a send only
# reads, another class's or a module's nothing extends from a class
# method's body, the module defined after it) leaves the builtin's call as
# it is: it defines the method.
class Early
  define_singleton_method(:e) { 1 }
end
class Other
  def self.define_singleton_method(n, &b) = "other #{n}"
end
class Opts
  def define_singleton_method(n) = n
end
module Unused
  def define_singleton_method(n, &b) = "unused #{n}"
end
module Elsewhere
  def define_singleton_method(n, &b) = "elsewhere #{n}"
end
Other.extend(Elsewhere)
class Plain
  send(:respond_to?, :define_singleton_method)
  define_singleton_method(:w) { 2 }
end
o = Object.new
o.define_singleton_method(:u) { 4 }
p Early.e, Plain.w, o.u
p Other.define_singleton_method(:z), Opts.new.define_singleton_method(:y)

class Late
  define_singleton_method(:t) { 5 }
  extend Elsewhere
end
class Installer
  def self.install(n)
    define_singleton_method(:i) { n }
    :ok
  end
end
module LateOpts
  def define_singleton_method(n, &b) = "late #{n}"
end
p Late.t, Installer.install(6), Installer.i
