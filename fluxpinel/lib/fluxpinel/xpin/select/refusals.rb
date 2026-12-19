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
          places = places.reject { |_, _, text| text.start_with?(WARNING) }
          @syntax = places.any? { |_, _, text| text.end_with?(SYNTAX_ERROR) }
          @list = places.map do |file, line, text|
            node = text.match(KIND)
            Refusal.new(file, line.to_i, text.sub(NODE, ""), node && node[2], node && node[3], node && node[1])
          end
        end

        # spinel compiled the program
        def ok? = @ok

        # Spinel failed, and not at a place that it refuses: a syntax
        # error, or a failure of the C compiler. A syntax error is a
        # failure with the interpreter too, so one such place is enough.
        def failure? = !@ok && (@list.empty? || @syntax)

        # what spinel says of a class of the table that the program does
        # not have (--ext-class), or nil
        def table = @lines.find { |l| l.start_with?("spinel: --ext-class ") }&.delete_prefix("spinel: ")
      end
    end
  end
end
