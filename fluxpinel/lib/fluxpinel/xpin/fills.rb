# fills.rb -- build/xpin/fills: the methods of the native part that the
# interpreter runs.
#
# The table of the kernel has no row that works for a method with a
# keyword parameter, and no row for a private method or for a method of
# the top level. The binary defines such a method from its source at its
# start, and its interpreter runs the method on the native object
# (src/walk.c, the fill of the kernel).
#
# `xpin build` asks the new binary for the list (FLUXPINEL_FILLS, with no
# program) and keeps it. A line has six fields with tabs:
#
#   KIND WRITES CLASS NAME FILE LINE
#
# KIND is one of four letters:
#
# - i: an instance method. A method of the top level is one of Object.
# - s: a method of the class.
# - n: an initialize with a keyword parameter. The interpreter cannot
#   make an object of the class.
# - g: a method of the top level that names a global variable or an
#   instance variable of the top level. The interpreter has another copy
#   of such a variable, so it does not define the method.
#
# WRITES is 1 for a method that writes an instance variable: the
# interpreter writes one of a native object only when the value fits the
# field, so a call of the method can raise (docs/design.md, section 5.1).

module Fluxpinel
  module Xpin
    class Fills
      FILE = "fills"
      Row = Struct.new(:kind, :writes, :cls, :name, :file, :line)

      # the list of the last build, or an empty one
      def self.read(root)
        path = File.join(root, "build/xpin", FILE)
        lines = File.file?(path) ? File.readlines(path, chomp: true) : []
        new(lines.map { |l| l.split("\t") }.select { |f| f.size == 6 }, root)
      end

      def initialize(rows, root)
        root = File.realpath(root) + "/"
        @rows = rows.map { |k, w, c, n, f, l| Row.new(k, w == "1", c, n, f.delete_prefix(root), l) }
      end

      def empty?
        @rows.empty?
      end

      def summary
        n = @rows.count { |r| !%w[n g].include?(r.kind) }
        "#{n} #{n == 1 ? 'method' : 'methods'} of the native part #{n == 1 ? 'runs' : 'run'} in the interpreter"
      end

      # a line for each method, for `xpin check`
      def lines
        @rows.map do |r|
          at = "(#{r.file}:#{r.line})"
          if r.kind == "n"
            "#{r.cls}.new #{at}: initialize has a keyword parameter, so the interpreter cannot make a #{r.cls}"
          elsif r.kind == "g"
            "#{r.name} #{at}: it names a global variable or an instance variable of the top level, " \
              "so the interpreter does not have the method"
          else
            name = "#{r.cls}#{r.kind == 's' ? '.' : '#'}#{r.name}"
            r.writes ? "#{name} #{at}: it writes an instance variable, so a call raises for a value that does not fit the field" : "#{name} #{at}"
          end
        end
      end
    end
  end
end
