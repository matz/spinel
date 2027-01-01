# mixin.rb -- the rule of an `include` or a `prepend` in a method body.
#
# spinel refuses such a call when the run gives the module (a parameter
# or a local), when the module is a builtin one, and when the module has
# a mixin hook: the ancestors of a class are those of the compile. The
# document of spinel (docs/limitations.md) has the mutation of a class
# through a receiver (`Klass.include(M)`) as a limit that an AOT compiler
# keeps, and has no row for the call in a method body.
#
#   include in a method body of a module the run computes, a builtin
#   module, or a module with a mixin hook (...) is not supported: ...
#
# The line of spinel has no node, so the rule names the node itself: a
# call of include or of prepend on the line, with no receiver or with
# self. The rule gives the call to the interpreter (eval_with.rb):
#
#   def self.helpers(*extensions)
#     include(*extensions)
#   end
#     ->
#   ::Fluxpinel.eval_with(self, "Base", "include(*extensions)", ["extensions"], [extensions], PATH, LINE)
#
# The interpreter alone has the module among the ancestors of the class:
# the code that the interpreter runs finds its methods, and the compiled
# part does not, and there `is_a?` answers with no module. The Edit has a
# note of it for the user. A module that hides a compiled method is an
# error at the call when a script gives the module or wrote the method
# (src/host.c, fx_mixes_compiled). When the program gives its own module,
# a call in the compiled part keeps the method of the class.
#
# The rule leaves three calls, and the interpreter then runs all of the
# program, with the module among the ancestors for each caller:
#
# - a call with a constant as an argument: spinel refuses that one for a
#   builtin module (the interpreter does not give `Comparable` to a class
#   of the compiled part) or for a mixin hook
# - a call in a `def` of the top level, where the class is that of the
#   caller
# - a program with no `load` and no `autoload` for the interpreter
#   (Mixin.lone): no file of the interpreter calls a method of the module

require_relative "../eval_with"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class Mixin
          NAMES = %w[include prepend].freeze
          WHY = / in a method body of a module the run computes, /
          NOTE = "the compiled part does not see the module or its methods"
          NAMED = [Prism::ConstantReadNode, Prism::ConstantPathNode].freeze
          BODIES = [Prism::ClassNode, Prism::ModuleNode].freeze

          LONE = "has no load and no autoload for the interpreter beside it, and the compiled part does not see the module"
          # the places that bring code to the interpreter
          LOADS = %w[load autoload].freeze

          # parts: the places of a program that spinel compiles. It
          # answers the first place of this rule when no place brings
          # code that can use the module, or nil.
          def self.lone(parts)
            return nil if parts.any? { |part| LOADS.include?(part.what) }
            parts.select { |part| NAMES.include?(part.what) }.min_by(&:to_a)
          end

          def takes?(refusal) = refusal.kind.nil? && NAMES.include?(name_of(refusal))

          def target(refusal) = ["CallNode", name_of(refusal)]

          def rewrite(node, place)
            return nil unless node.receiver.nil? || node.receiver.is_a?(Prism::SelfNode)
            return nil if node.arguments.nil? || node.block
            call = node.name == :include ? "an include" : "a prepend"
            if node.arguments.arguments.any? { |arg| NAMED.include?(arg.class) }
              return Skip.new("#{call} of a module that the call names")
            end
            unless place.locate.path(node).any? { |above| BODIES.include?(above.class) }
              return Skip.new("#{call} in a method of the top level")
            end
            EvalWith.edit(node, place, node.name.to_s, NOTE)
          end

          private

          # the name of the call of the refusal, or nil
          def name_of(refusal)
            at = refusal.why =~ WHY
            at && refusal.why[0...at]
          end
        end
      end
    end
  end
end
