# refusals.rb -- what spinel says about a program that it does not compile.
#
# A line of spinel about a place of the program is `spinel: FILE:LINE:
# TEXT` on its stderr (docs/limitations.md of spinel). FILE can have a
# colon. Such a line is a place that spinel refuses, with two exceptions:
# a warning, and a syntax error that spinel finds after the parse. The
# count that spinel writes after the places is not the sign of a refusal:
# spinel stops with no count at some places, such as `binding` as an
# object.
#
# TEXT can end with the node of the place:
#
#   unsupported call: node 63 (CallNode `load`) recv=-/ty-1 argc=1 arg0ty6
#
# The kind of the node and its name are what a rule reads (rules.rb). The
# number is the one of spinel, and no number of Prism.

module Fluxpinel
  module Xpin
    module Select
      class Refusals
        PLACE = /\Aspinel: (.+?):(\d+): (.*)\z/
        NODE = /: node \d+ \(.*\z/
        KIND = /: node \d+ \((\w+)(?: `([^`]*)`)?\)/
        WARNING = "warning: "
        SYNTAX_ERROR = "(SyntaxError)"

        # file: as spinel names it. why: the text with no node. kind and
        # name: those of the node, or nil.
        Refusal = Struct.new(:file, :line, :why, :kind, :name) do
          def place = "#{file}:#{line}"
        end

        # the lines of the output of spinel
        attr_reader :lines
        # the places that spinel refuses
        attr_reader :list

        # ok: spinel made its output. lines: its stdout and stderr.
        def initialize(ok, lines)
          @ok = ok
          @lines = lines
          places = lines.filter_map { |l| l.match(PLACE)&.captures }.reject { |_, _, text| text.start_with?(WARNING) }
          @syntax = places.any? { |_, _, text| text.end_with?(SYNTAX_ERROR) }
          @list = places.map do |file, line, text|
            node = text.match(KIND)
            Refusal.new(file, line.to_i, text.sub(NODE, ""), node && node[1], node && node[2])
          end
        end

        # spinel compiled the program
        def ok? = @ok

        # Spinel failed, and not at a place that it refuses: a syntax
        # error, or a failure of the C compiler. A syntax error is a
        # failure with the interpreter too, so one such place is enough.
        def failure? = !@ok && (@list.empty? || @syntax)
      end
    end
  end
end
