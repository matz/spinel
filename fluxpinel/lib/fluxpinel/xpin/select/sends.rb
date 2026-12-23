# sends.rb -- the sends of a class that has a define_method of the
# interpreter.
#
# The interpreter runs a define_method with a name of the run
# (rules/define_method.rb), and the interpreter alone has the method.
# spinel compiles a send with a name of the run to a choice between the
# methods that it knows, and the rest goes to method_missing:
#
#   def method_missing(name, *args)
#     self.class.define_method(name) { ... }   # the interpreter runs it
#     send(name, *args)                        # compiled: method_missing again
#   end
#
# So a send of the class or the module around such a define_method asks
# the interpreter first (Fluxpinel.defines? and Fluxpinel.call of
# kernel/fluxpinel.rb of the kit):
#
#   send(name, *args)
#     ->
#   (::Fluxpinel.defines?(self, name.to_s) ? ::Fluxpinel.call(self, name.to_s, [*args]) : send(name, *args))
#
# The interpreter calls a method that it runs itself. For any other name
# the send is the compiled one, as with no rewrite: the interpreter does
# not reach each method that a compiled send reaches (a private method is
# one), so it takes no other call.
#
# spinel does not refuse such a send, so no refusal names it. The rule of
# define_method names its node, and this file finds the sends from there:
# the calls of send and __send__ in the methods of the class (a def with
# no receiver), with no receiver or with `self`, and with a name that is
# no literal.
#
# Some of those sends stay as they are, with the reason for the user:
#
# - a name that is no local variable: the new text has the name 3
#   times, and another expression can do something at each read
# - a send on more than one line, or with a heredoc: the new text has
#   the arguments two times, and each line of the file keeps its number
# - a send with a block or with keywords: Fluxpinel.call takes an Array of
#   arguments and nothing else
# - a send in the arguments of another send that changes
# - a public_send: Fluxpinel.call calls a private method too

require "prism"
require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      module Sends
        NAMES = %i[send __send__ public_send].freeze
        NOTE = "the interpreter calls a method that it defined"
        # a node with a self of its own
        HOMES = [Prism::ClassNode, Prism::ModuleNode, Prism::SingletonClassNode].freeze

        # node: a define_method that the interpreter runs. place: its file
        # (Rules::Place). It answers the sends of the class or the module
        # around the node: an Edit, or a Skip with the reason, with the
        # line of each send. A define_method at the top level or in
        # `class << self` has no such send.
        def self.edits(node, place)
          home = place.locate.path(node).reverse.find { |n| HOMES.include?(n.class) }
          return [] if home.nil? || home.is_a?(Prism::SingletonClassNode) || home.body.nil?
          sends = []
          collect(home.body, false, sends)
          sends.reject! { |send| inside?(send, node) }
          taken = []
          sends.map do |send|
            edit = taken.any? { |outer| inside?(send, outer) } ? Skip.new("a send in the arguments of a send") : edit(send, place)
            taken << send if edit.is_a?(Edit)
            [edit, send.location.start_line]
          end
        end

        # the sends below node, in the methods of the class, a send
        # before the sends in its arguments
        def self.collect(node, in_def, found)
          return if HOMES.include?(node.class)
          if node.is_a?(Prism::DefNode)
            return if node.receiver
            in_def = true
          end
          found << node if in_def && send?(node)
          node.compact_child_nodes.each { |child| collect(child, in_def, found) }
        end

        # a send to self with a name of the run
        def self.send?(node)
          return false unless node.is_a?(Prism::CallNode) && NAMES.include?(node.name)
          return false unless node.receiver.nil? || node.receiver.is_a?(Prism::SelfNode)
          name = node.arguments&.arguments&.first
          !name.nil? && !name.is_a?(Prism::SymbolNode) && !name.is_a?(Prism::StringNode)
        end

        def self.inside?(node, outer)
          node.location.start_offset >= outer.location.start_offset && node.location.end_offset <= outer.location.end_offset
        end

        # a heredoc starts at node or below it: its text is on the next
        # lines, and the location of the node ends on the first one
        def self.heredoc?(node)
          return true if node.respond_to?(:opening) && node.opening.to_s.start_with?("<<")
          node.compact_child_nodes.any? { |child| heredoc?(child) }
        end

        def self.edit(node, place)
          what = "a #{node.name}"
          return Skip.new("#{what} calls no private method, and the interpreter calls one") if node.name == :public_send
          return Skip.new("#{what} with a block") if node.block
          name, *rest = node.arguments.arguments
          return Skip.new("#{what} with a name that is no local variable") unless name.is_a?(Prism::LocalVariableReadNode)
          if rest.any? { |arg| arg.is_a?(Prism::KeywordHashNode) || arg.is_a?(Prism::ForwardingArgumentsNode) }
            return Skip.new("#{what} with keywords")
          end
          at = node.location
          return Skip.new("#{what} on more than one line") if at.end_line != at.start_line
          return Skip.new("#{what} with a heredoc") if rest.any? { |arg| heredoc?(arg) }
          args = rest.empty? ? nil : place.source.byteslice(rest.first.location.start_offset...rest.last.location.end_offset)
          own = "#{'self.' if node.receiver}#{node.name}(#{[name.name, args].compact.join(', ')})"
          text = "(::Fluxpinel.defines?(self, #{name.name}.to_s) ? " \
                 "::Fluxpinel.call(self, #{name.name}.to_s, #{args ? "[#{args}]" : 'nil'}) : #{own})"
          Edit.new(at.start_offset, at.end_offset, text, node.name.to_s, NOTE)
        end
      end
    end
  end
end
