# consts.rb -- the constants of the program, for the interpreter.
#
# spinel keeps a constant of the program in a C variable. The interpreter
# of the binary has no way to that variable: a table of the kernel names
# the classes and their methods only. In a program with a place that the
# interpreter runs, each assignment of a constant thus gets a second
# statement on its line:
#
#   LIMIT = 10    ->    LIMIT = 10; ::Fluxpinel.constant(Object, "LIMIT", LIMIT)
#
# The call gives the value to the interpreter (kernel/fluxpinel.rb of
# the kit). spinel boxes the value for the call as it knows the constant,
# nil included, and the constant keeps its type in native code. An object
# is the same object on the two sides.
#
# The assignments with such a statement are `NAME = value`,
# `NAME ||= value` and `Mod::NAME = value`, as a statement of the top
# level or of the body of a class or a module. In a body, the module of
# the constant is `self`. Any other assignment stays as it is (under an
# `if`, in a block, `A, B = 1, 2`): the interpreter does not see such a
# constant, and a read of it there raises NameError.
#
# An edit adds text and takes none, so each line keeps its number
# (edit.rb).

require "prism"
require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      module Consts
        TOP = "Object"
        BODY = "self"

        # The edits of a file. root: the root of its text (Locate#root).
        def self.edits(root)
          out = []
          statements(root.statements, TOP, out)
          out
        end

        def self.statements(stmts, mod, out)
          return unless stmts.is_a?(Prism::StatementsNode)
          stmts.body.each do |node|
            case node
            when Prism::ConstantWriteNode, Prism::ConstantOrWriteNode
              out << give(node, mod, node.name.to_s, node.name.to_s)
            when Prism::ConstantPathWriteNode
              edit = path(node, node.target)
              out << edit if edit
            when Prism::ClassNode, Prism::ModuleNode
              statements(node.body, BODY, out)
            end
          end
        end

        # `Mod::NAME = value`, and `::NAME = value` for a constant of
        # Object. nil for a target that is not on one line.
        def self.path(node, target)
          return nil if target.name.nil? || target.slice.include?("\n")
          mod = target.parent ? target.parent.slice : TOP
          give(node, mod, target.name.to_s, target.slice)
        end

        # mod: the text of the module. read: the text that reads the
        # constant after the assignment.
        def self.give(node, mod, name, read)
          at = node.location.end_offset
          Edit.new(at, at, "; ::Fluxpinel.constant(#{mod}, #{name.inspect}, #{read})", nil)
        end
      end
    end
  end
end
