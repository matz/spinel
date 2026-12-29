# refusals.rb -- what spinel says about a program that it does not compile.
#
# A line of spinel about a place of the program is `spinel: FILE:LINE:
# TEXT` on its stderr (docs/limitations.md of spinel). FILE can have a
# colon. Such a line is a place that spinel refuses, with two exceptions:
# a warning, and a syntax error that spinel finds after the parse. The
# count that spinel writes after the places is not the sign of a refusal:
# spinel stops with no count at some places.
#
# One kind of warning is a place for the interpreter too:
#
#   spinel: FILE:LINE: warning: eval is not supported (raises NotImplementedError when reached)
#
# spinel compiles such a place to a raise of NotImplementedError and makes
# its output. For the names of RAISED (the evals of a String of the run
# time, and `binding` as an object), the place counts as one that spinel
# refuses: ok? is false, and raised? is true. The choice of --select gets
# the place as a refusal with no node (rules/erb_binding.rb has the rule
# of one such place). The same warning with another
# name stays a warning: spinel tells it for a place that the program can
# pass by, and the binary of spinel alone is often right.
#
# TEXT can end with the node of the place:
#
#   unsupported call: node 63 (CallNode `load`) recv=-/ty-1 argc=1 arg0ty6
#
# The kind of the node, its name and its receiver are what a rule reads
# (rules.rb). The number is the one of spinel, and no number of Prism. The
# line has no column, and one such line can stand for two refused nodes
# on one line of the program.

module Fluxpinel
  module Xpin
    module Select
      class Refusals
        PLACE = /\Aspinel: (.+?):(\d+): (.*)\z/
        NODE = /: node \d+ \(.*\z/
        KIND = /: node \d+ (\((\w+)(?: `([^`]*)`)?\).*)\z/
        WARNING = "warning: "
        SYNTAX_ERROR = "(SyntaxError)"
        # the warning of a constant that no file of the program defines
        UNDEFINED = /\Awarning: uninitialized constant (\S+): defined nowhere in the program/
        # the names of the warning of a place that spinel compiles to a
        # raise, for which the place goes to the interpreter
        RAISED = %w[eval instance_eval class_eval module_eval binding Kernel#binding].freeze
        RAISES = /\Awarning: ((?:#{Regexp.union(RAISED).source}) is not supported) \(raises NotImplementedError when reached\)\z/

        # file: as spinel names it. why: the text with no node. kind and
        # name: those of the node, or nil. node: the text of spinel about
        # the node, from its kind on, or nil.
        Refusal = Struct.new(:file, :line, :why, :kind, :name, :node) do
          def place = "#{file}:#{line}"

          # the node is a call with no receiver (`recv=-/...`)
          def bare_call? = !node.nil? && node.include?(" recv=-/")
        end

        # the lines of the output of spinel
        attr_reader :lines
        # the places that spinel refuses
        attr_reader :list
        # The constants that spinel finds in no file of the program, as
        # the program names them (`A::B`, or `B` in the body of A). spinel
        # names such a constant at one of its reads only.
        attr_reader :undefined

        # ok: spinel made its output. lines: its stdout and stderr.
        def initialize(ok, lines)
          @ok = ok
          @lines = lines
          places = lines.filter_map { |l| l.match(PLACE)&.captures }
          @undefined = places.filter_map { |_, _, text| text[UNDEFINED, 1] }.uniq
          raises, places = places.partition { |_, _, text| text.match?(RAISES) }
          places = places.reject { |_, _, text| text.start_with?(WARNING) }
          @syntax = places.any? { |_, _, text| text.end_with?(SYNTAX_ERROR) }
          @list = places.map do |file, line, text|
            node = text.match(KIND)
            Refusal.new(file, line.to_i, text.sub(NODE, ""), node && node[2], node && node[3], node && node[1])
          end
          @raises = raises.map { |file, line, text| Refusal.new(file, line.to_i, text[RAISES, 1], nil, nil, nil) }
          @list += @raises
        end

        # spinel compiled the program, and no place of its output is a
        # raise in place of the code
        def ok? = @ok && @raises.empty?

        # spinel made its output, with a raise at a place of RAISED
        def raised? = @ok && !@raises.empty?

        # Spinel failed, and not at a place that it refuses: a syntax
        # error, or a failure of the C compiler. A syntax error is a
        # failure with the interpreter too, so one such place is enough.
        # A place of RAISED is no reason for spinel to fail.
        def failure? = !@ok && (@list.size == @raises.size || @syntax)

        # what spinel says of a class of the table that the program does
        # not have (--ext-class), or nil
        def table = @lines.find { |l| l.start_with?("spinel: --ext-class ") }&.delete_prefix("spinel: ")
      end
    end
  end
end
