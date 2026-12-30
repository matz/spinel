# `module M ... end if defined?(M)`, the form a library patches another in: a
# reopening where M was opened ahead of it, nothing where it was not.
module Rack
  module Utils
    def escape(s) = "rack #{s}"
    def unescape(s) = "rack #{s}"
    def keep(s) = "kept #{escape(s)}"
    module_function :escape, :unescape, :keep
  end
  class Builder
    def self.app = "app"
    def run = "run"
  end
end
p Rack::Utils.keep("a"), Rack::Builder.new.run

module Rack
  module Utils
    undef_method :unescape
    def unescape(s) = "new #{s}"
    module_function :unescape

    undef_method :escape
    def escape(s) = "new #{s}"
    module_function :escape
  end
end if defined?(Rack::Utils)
p Rack::Utils.keep("a"), Rack::Utils.escape("a"), Rack::Utils.unescape("b")

if defined?(::Rack::Builder)
  class Rack::Builder
    def run = "patched #{super_run}"
    def super_run = "run"
  end
end
p Rack::Builder.new.run, Rack::Builder.app

module Absent
  def self.x = 1
end if defined?(Absent)
p defined?(Absent)

module Rack::Late
  def self.name_of = "late, patched"
end if defined?(Rack::Late)
p defined?(Rack::Late)
module Rack
  module Late
    def self.name_of = "late"
  end
end
p Rack::Late.name_of

# another module of the same last name
module Other
  module Tools
    def self.x = "other"
  end
end
module Tools
  def self.x = "top"
end if defined?(Tools)
p Other::Tools.x
class Other::Mark
  def self.x = "other"
end
class Compat
  def self.x = "compat"
end
Mark = Compat unless defined?(Mark)
p Mark, Mark.x, Other::Mark.x

class View
  include Rack::Utils
  def show(s) = [escape(s), unescape(s), keep(s)]
end
p View.new.show("v")
