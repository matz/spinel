# copy.rb -- the text of a copy of a file of the program.
#
# spinel reads a file that the rewrite changes from a copy in another
# directory (stage.rb). It makes `__FILE__` and `__dir__` of a file from
# the real path of what it reads, so a copy gets the two as text:
#
#   __FILE__    ->    "/the/path/of/the/file.rb"
#   __dir__     ->    "/the/path/of/the"
#
# `__FILE__` of the main file stays: spinel gives it the path of the
# command line, which is the same in the copy.
#
# The copy of the main file starts with `require "fluxpinel"`, which
# gives the program the calls of the interpreter (kernel/fluxpinel.rb of
# the kit). The require goes before the first statement, on the line of
# that statement.

require_relative "edit"
require_relative "locate"

module Fluxpinel
  module Xpin
    module Select
      module Copy
        API = 'require "fluxpinel"; '

        # source: the text of the file. file: its real path. main: it is
        # the main file. A text that does not parse stays as it is: spinel
        # reports it.
        def self.text(source, file, main)
          locate = Locate.new(source)
          return source unless locate.ok?
          edits = []
          locate.walk(locate.root) do |node|
            at = node.location
            if node.is_a?(Prism::SourceFileNode)
              edits << Edit.new(at.start_offset, at.end_offset, file.inspect, nil) unless main
            elsif dir?(node)
              edits << Edit.new(at.start_offset, at.end_offset, File.dirname(file).inspect, nil)
            end
          end
          out = Edits.apply(source, edits).first
          first = locate.root.statements.body.first
          return out unless main && first
          # no edit is before the first statement, so its byte is the same
          at = first.location.start_offset
          out.byteslice(0, at) + API.b + out.byteslice(at..)
        end

        def self.dir?(node)
          node.is_a?(Prism::CallNode) && node.name == :__dir__ && node.receiver.nil? && node.arguments.nil? && node.block.nil?
        end
      end
    end
  end
end
