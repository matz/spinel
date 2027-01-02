# consts.rb -- the constants of the program, for the interpreter.
#
# spinel keeps a constant of the program in a C variable. The interpreter
# of the binary has no way to that variable: a table of the kernel names
# the classes and their methods only. In a program with a place that the
# interpreter runs, each assignment of a constant thus gets a second
# statement on its line:
#
#   LIMIT = 10    ->    LIMIT = 10; ::Fluxpinel.constant(::Object, "LIMIT", LIMIT)
#
# The call gives the value to the interpreter (kernel/fluxpinel.rb of
# the kit). spinel boxes the value for the call as it knows the constant,
# nil included, and the constant keeps its type in native code. An object
# is the same object on the two sides.
#
# The assignments with such a statement are `NAME = value` and
# `NAME ||= value`, as a statement of the top level or of the body of a
# class or a module. In a body, the module of the constant is `self`.
# Any other assignment stays as it is (under an `if`, in a block,
# `A, B = 1, 2`, `Mod::NAME = value`): the interpreter does not see such
# a constant, and a read of it there raises NameError.
#
# A later statement of the same body can be a loop on the constant with
# a `const_set` in its block. The statement of the constant then follows
# the last such loop:
#
#   KINDS = { "Round" => 1 }
#   KINDS.each { |name, _| const_set(name, Class.new(Shape)) }; ::Fluxpinel.constant(self, "KINDS", KINDS)
#
# spinel makes the classes of such a loop over a Hash literal at compile
# time, and only when nothing takes the Hash before the loop. With the
# call before the loop, spinel refuses the `Class.new`. Until the end of
# the loop, the interpreter does not have the constant: a read of it
# there raises NameError. Any other loop
# on a constant (`FILES.each { |f| load f }`) leaves the statement after
# the assignment.
#
# `Mod::NAME = value` has no statement for two reasons. The statement
# would run the text of `Mod` again, which can be a call. It would also
# read `Mod::NAME` from outside of the module, which raises NameError
# for a private constant.
#
# An edit adds text and takes none, so each line keeps its number
# (edit.rb).

require "prism"
require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      module Consts
        # with `::`: a module of the program can have a constant Object
        TOP = "::Object"
        BODY = "self"

        # The edits of a file. root: the root of its text (Locate#root).
        def self.edits(root)
          out = []
          statements(root.statements, TOP, out)
          out
        end

        def self.statements(stmts, mod, out)
          return unless stmts.is_a?(Prism::StatementsNode)
          stmts.body.each_with_index do |node, index|
            case node
            when Prism::ConstantWriteNode, Prism::ConstantOrWriteNode
              out << give(after(stmts.body, index, node.name), mod, node.name.to_s)
            when Prism::ClassNode, Prism::ModuleNode
              statements(node.body, BODY, out)
            end
          end
        end

        # The statement that the call follows: the last later statement
        # of the body that is a loop on the constant with a `const_set`
        # in its block, or the assignment.
        def self.after(body, index, name)
          last = body.rindex { |node| loop_on?(node, name) }
          last && last > index ? body[last] : body[index]
        end

        def self.loop_on?(node, name)
          node.is_a?(Prism::CallNode) && node.block.is_a?(Prism::BlockNode) &&
            node.receiver.is_a?(Prism::ConstantReadNode) && node.receiver.name == name &&
            const_set?(node.block)
        end

        def self.const_set?(node)
          return true if node.is_a?(Prism::CallNode) && node.name == :const_set
          node.compact_child_nodes.any? { |child| const_set?(child) }
        end

        # node: the statement that the call follows. mod: the text of the
        # module of the constant
        def self.give(node, mod, name)
          at = node.location.end_offset
          Edit.new(at, at, "; ::Fluxpinel.constant(#{mod}, #{name.inspect}, #{name})", nil)
        end
      end
    end
  end
end
