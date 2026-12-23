# define_method.rb -- the rule of `define_method`.
#
# spinel compiles a define_method whose method it knows when it compiles,
# and refuses the other ones. The first reason is a name that the program
# makes when it runs:
#
#   Module#define_method with a non-literal name is not supported; ...
#
# The line of spinel has no node, so the rule names the node itself: a
# call of define_method on the line. A define_method with a receiver
# (`self.class.define_method(name) { ... }`) is a refusal with a node:
#
#   unsupported call: node N (CallNode `define_method`) recv=CallNode/...
#
# The rule gives the call to the interpreter, with its receiver and its
# block (eval_with.rb):
#
#   define_method("#{name}_at") { name }
#     ->
#   ::Fluxpinel.eval_with(self, "Scope", "define_method(...) { name }", ["name"], [name], PATH, LINE)
#
# The interpreter defines the method, and the interpreter alone has it. A
# call of the method in the code that the interpreter runs finds it. The
# compiled part does not: a call there, a send, respond_to? and
# instance_methods do not see the method. The Edit has a note of it for
# the user. A send of the class around the define_method asks the
# interpreter first, which calls a method that it defined (sends.rb).
#
# The rule leaves a define_method with no block of its own (`&blk`, or a
# Proc or a Method as an argument): such a body can be one of the
# compiled part.

require_relative "../eval_with"
require_relative "../sends"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class DefineMethod
          WHY = "Module#define_method "
          NOTE = "the compiled part does not see a method that it defines"

          def takes?(refusal)
            return refusal.why.start_with?(WHY) if refusal.kind.nil?
            refusal.kind == "CallNode" && refusal.name == "define_method"
          end

          def target(_refusal) = %w[CallNode define_method]

          def rewrite(node, place)
            return Skip.new("a define_method with no block of its own") unless node.block.is_a?(Prism::BlockNode)
            EvalWith.edit(node, place, "define_method", NOTE)
          end

          # the sends of the class, which can call the method (sends.rb)
          def also(node, place) = Sends.edits(node, place)
        end
      end
    end
  end
end
