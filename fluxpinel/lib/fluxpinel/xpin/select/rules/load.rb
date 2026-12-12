# load.rb -- the rule of `load(path)`.
#
# spinel compiles a load of a path that it knows at compile time, and
# refuses any other:
#
#   unsupported call: node N (CallNode `load`) ...
#
# The rule gives the file to the interpreter:
#
#   load(path)    ->    (::Fluxpinel.load(path); true)
#
# Fluxpinel.load runs the file at the top level, as load does, and reads
# the path as load of the interpreter does. It answers the value of the
# last statement of the file, so the text answers true itself, as load
# does.
#
# The rule leaves a load with a second argument (the wrap), with a splat
# or with a block, and one that is on more than one line.

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class Load
          def takes?(refusal)
            refusal.kind == "CallNode" && refusal.name == "load"
          end

          def rewrite(node, source)
            # a load of another receiver is not the load of Kernel: the call
            # of the interpreter that an earlier round wrote is one
            return nil if node.receiver
            return Skip.new("a load with a block") if node.block
            args = node.arguments ? node.arguments.arguments : []
            return Skip.new("a load with #{args.size} arguments") unless args.size == 1
            arg = args.first
            if arg.is_a?(Prism::SplatNode) || arg.is_a?(Prism::KeywordHashNode) || arg.is_a?(Prism::ForwardingArgumentsNode)
              return Skip.new("a load whose argument is not one value")
            end
            at = node.location
            return Skip.new("a load on more than one line") unless at.start_line == at.end_line
            path = source.byteslice(arg.location.start_offset...arg.location.end_offset)
            Edit.new(at.start_offset, at.end_offset, "(::Fluxpinel.load(#{path}); true)", "load")
          end
        end
      end
    end
  end
end
