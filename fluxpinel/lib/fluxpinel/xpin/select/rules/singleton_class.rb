# singleton_class.rb -- the rule of `singleton_class`.
#
# spinel refuses a singleton class as an object. Its document
# (docs/limitations.md of spinel) has the limit with the ones that an AOT
# compiler keeps:
#
#   Object#singleton_class is not supported by AOT compilation: ...
#
# The line of spinel has no node, so the rule names the node itself: a
# call of singleton_class on the line. A program takes the singleton
# class to call a method on it, so the rule gives the whole call to the
# interpreter (eval_with.rb): the call that has the singleton_class as
# its receiver, and each call on the answer of that one:
#
#   singleton_class.class_eval do
#     define_method(option) { value }
#   end
#     ->
#   ::Fluxpinel.eval_with(self, "Scope", "singleton_class.class_eval do ...", ["option", "value"], [option, value], PATH, LINE)
#
# A method that the interpreter defines there is one of the interpreter
# alone: the code that the interpreter runs finds it, and the compiled
# part does not. The Edit has a note of it for the user.
#
# The rule leaves a singleton_class with no call on it (a value for a
# local or an argument): the answer of the interpreter would be a value
# of the compiled part, which does not call its methods.

require_relative "../eval_with"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class SingletonClass
          WHY = "Object#singleton_class "
          NOTE = "the compiled part does not see a method that it defines"

          def takes?(refusal) = refusal.kind.nil? && refusal.why.start_with?(WHY)

          def target(_refusal) = %w[CallNode singleton_class]

          def rewrite(node, place)
            return nil unless node.receiver.nil? || node.receiver.is_a?(Prism::SelfNode)
            call = whole(node, place)
            # the compiled part does not call the methods of a value of
            # the interpreter
            return Skip.new("a singleton_class that is a value") if call.equal?(node)
            EvalWith.edit(call, place, "singleton_class", NOTE)
          end

          private

          # the outermost call of the chain that starts at node
          def whole(node, place)
            place.locate.path(node)[0...-1].reverse_each do |above|
              break unless above.is_a?(Prism::CallNode) && above.receiver.equal?(node)
              node = above
            end
            node
          end
        end
      end
    end
  end
end
