# module_function right after a begin whose body and rescue clauses each end
# with a def of the method: the module's own method is the def that ran.
module Src
  def quote(s, by = "'") = "#{by}#{s}#{by}"
end
module Body
  MARK = "<"
  begin
    Integer("1")
    def h(v, w = 2) = "#{MARK}body:#{v}:#{w}"
  rescue ArgumentError
    def h(v, w = 3) = "clause:#{v}:#{w}"
  end
  module_function :h
end
module Clause
  begin
    Integer("zz")
    def h(v) = "body:#{v}"
  rescue TypeError
    def h(v) = "type:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
  module_function "h"
end
module Nested
  begin
    Integer("zz")
    define_method(:h, Src.instance_method(:quote))
  rescue ArgumentError
    begin
      Float("zz")
      def h(v) = "float:#{v}"
    rescue ArgumentError
      if RUBY_VERSION >= "1.9"
        def h(v)
          yield v
        end
      else
        def h(v) = "old:#{v}"
      end
    end
  end
  module_function :h
end
module Unbound
  begin
    Integer("1")
    define_method(:h, Src.instance_method(:quote))
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
  module_function :h
end
# (a def after the word is the instances' alone)
module Later
  begin
    Integer("1")
    def h(v) = "body:#{v}"
  rescue ArgumentError
    def h(v) = "clause:#{v}"
  end
  module_function :h
  def other(v) = "other:#{v}"
end
class A; include Body; def go = h(1); end
class B; include Clause; def go = h(1); end
class C; include Nested; def go = h(1) { |v| v + 1 }; end
class D; include Unbound; def go = h(1, "|"); end
class E; include Later; def go = h(1) + other(2); end
p Body.h(5), Body.h(5, 6), Clause.h(5), Nested.h(5) { |v| v * 2 }, Unbound.h(5), Later.h(5)
p A.new.go, B.new.go, C.new.go, D.new.go, E.new.go
p [Body, Clause, Unbound, Later].map { |m| m.respond_to?(:h) }, Later.respond_to?(:other)
p [A.new, B.new, D.new, E.new].map { |o| (o.h(1) rescue $!.class) }
