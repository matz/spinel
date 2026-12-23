# A begin rescue LoadError whose statements define methods and load nothing: the clause never runs, so a
# module_function of the name copies the begin's def, not the clause's.
module Esc
  def html_escape(s) = s.to_s.gsub("&", "&amp;").gsub("<", "&lt;")
end
module Er
  begin
    define_method(:h, Esc.instance_method(:html_escape))
  rescue LoadError
    def h(value)
      value.to_s.gsub(/[&<>"']/, "?")
    end
  end
  module_function :h
end
module Fmt
  begin
    def wrap(s) = "[#{s}]"
  rescue LoadError
    if RUBY_VERSION >= '1.9'
      def wrap(s) = "(#{s})"
    else
      def wrap(s) = "{#{s}}"
    end
  end
  module_function :wrap
end
p Er.h("a<b&c")
p Fmt.wrap("x")

# ...but a def a method_added hook of the class or one it is under sees may raise it: that clause stays
class Hooked
  def self.method_added(n)
    raise LoadError, "no" if n == :boom
  end
end
class Sub < Hooked
  begin
    def boom = 1
  rescue LoadError
    p :rescued
  end
end
module Plain
  begin
    def calm = 2
  rescue LoadError
    p :never
  end
end
