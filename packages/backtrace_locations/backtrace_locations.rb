# Exception#backtrace_locations, loaded by the parser for a program that
# calls it, and reached through the analysis' rename
# (desugar_backtrace_locations): `e.backtrace_locations` becomes
# `__sp_backtrace_locations(e)`. The Locations are made of the frames
# Exception#backtrace answers, when it is read: a release build's is the
# raise point's frame alone. nil for an exception never raised and for one
# #set_backtrace gave its Strings, as CRuby's.
class Thread
  module Backtrace
    # 1 when e's backtrace is the frames of a raise (lib/sp_poly_cold.c)
    native_func :__from_raise, [:any], :int, "sp_exc_bt_from_raise"

    class Location

      def initialize(frame)
        @frame = frame
        md = /\A(.*):(\d+):in [`'](.*)'\z/.match(frame)
        if md
          @path = md[1]
          @lineno = md[2].to_i
          @label = md[3]
        else
          @path = frame
          @lineno = 0
          @label = nil
        end
      end

      def path
        @path
      end

      def lineno
        @lineno
      end

      def label
        @label
      end

      # the label without its `block in ` and owner: `bar` of `Foo#bar`
      def base_label
        l = @label
        return nil if l.nil?
        l = l.sub(/\Ablock (\(\d+ levels\) )?in /, "")
        return l if l.start_with?("<")
        i = l.rindex("#") || l.rindex(".")
        i ? l[(i + 1)..] : l
      end

      def absolute_path
        File.expand_path(@path)
      end

      def to_s
        @frame
      end

      def inspect
        @frame.inspect
      end
    end
  end
end

def __sp_backtrace_locations(e)
  return nil if Thread::Backtrace.__from_raise(e) == 0
  bt = e.backtrace
  return nil if bt.nil?
  bt.map { |f| Thread::Backtrace::Location.new(f) }
end
