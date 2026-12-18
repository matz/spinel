# undefined.rb -- the reads of a constant that the program defines
# nowhere.
#
# The code that the interpreter runs can define a constant: a file of a
# load, or a file of an autoload (rules/autoload.rb). Such a constant is
# one of the interpreter alone. spinel finds it in no file of the program
# and warns at one of its reads:
#
#   warning: uninitialized constant Words::LIST: defined nowhere in the program
#
# The binary of spinel raises NameError at each read. So each read goes to
# the interpreter (eval_with.rb, kernel/fluxpinel.rb of the kit):
#
#   Words::LIST    ->    ::Fluxpinel.eval_with(self, "Scope", "Words::LIST", nil, nil, PATH, LINE)
#
# The interpreter reads the constant with the classes and modules around
# the place, as the read of the user does, and an autoload of the constant
# runs there. A constant that the interpreter does not have raises
# NameError, as it does in the binary of spinel.
#
# spinel names the constant as the program names it, at one read only.
# The reads are thus the nodes with the same text, in each file of the
# program. A read of a constant under such a constant (`Words::LIST` for
# Words) goes to the interpreter as a whole. A read with that text can be one of a constant that the
# compiled part has (the same name in another module). The interpreter
# reads such a constant too (consts.rb), so the rewrite of that read keeps
# its value.
#
# Two reads stay as they are: the operand of `defined?`, and the name of a
# class or a module in its definition.
#
# spinel warns in the same way of a constant that the program assigns,
# when it does not know the type of the value:
#
#   LIST = Words::ALL.sort    # Words::ALL is of the interpreter alone
#
# spinel then names LIST, and not Words::ALL. The interpreter does not
# have LIST, so a program with such an assignment has no choice
# (`assigned`, select.rb).

require "prism"
require_relative "edit"
require_relative "eval_with"

module Fluxpinel
  module Xpin
    module Select
      module Undefined
        READS = [Prism::ConstantReadNode, Prism::ConstantPathNode].freeze

        # The reads of the constants in a file: an Edit for each one, or a
        # Skip with the reason, with the line of the read. place: the file
        # (Rules::Place). names: the constants, as spinel names them.
        def self.edits(place, names)
          found = []
          reads(place.locate.root, names, place, [], found)
          found
        end

        def self.reads(node, names, place, above, found)
          return if node.is_a?(Prism::DefinedNode)
          if READS.include?(node.class) && under?(node, names, place)
            found << [edit(node, place, above), node.location.start_line]
            return
          end
          here = above + [node]
          node.compact_child_nodes.each do |child|
            next if definition?(node) && child.equal?(node.constant_path)
            reads(child, names, place, here, found)
          end
        end

        def self.definition?(node) = node.is_a?(Prism::ClassNode) || node.is_a?(Prism::ModuleNode)

        # The first assignment in a file of a constant with the last name
        # of one of the constants: the name and the line, or nil. spinel
        # also warns of a constant of the program, when it does not know
        # the type of its value (`LIST = Words::ALL.sort`, with Words::ALL
        # a constant of the interpreter alone). The interpreter does not
        # have such a constant, so the rewrite of its reads is wrong.
        def self.assigned(node, names)
          kind = node.class.name.delete_prefix("Prism::")
          if kind.match?(/\AConstant.*(Write|Target)Node\z/)
            name = (node.respond_to?(:name) ? node.name : node.target.name).to_s
            return [name, node.location.start_line] if names.any? { |n| n.split("::").last == name }
          end
          node.compact_child_nodes.each do |child|
            found = assigned(child, names)
            return found if found
          end
          nil
        end

        # the text of a read, as spinel names the constant
        def self.name_of(node, place) = place.text(node).delete(" \t\n")

        # The read is one of such a constant, or of a constant under one
        # (`Words::LIST` for Words): the interpreter alone has that one
        # too.
        def self.under?(node, names, place)
          while READS.include?(node.class)
            return true if names.include?(name_of(node, place))
            node = node.is_a?(Prism::ConstantPathNode) ? node.parent : nil
          end
          false
        end

        def self.edit(node, place, above)
          name = name_of(node, place)
          what = "read of #{name}"
          scope = EvalWith.scope_of(above, place)
          return Skip.new("a #{what} in a class with a path in its name") if scope.nil?
          at = node.location
          lines = "\n" * (at.end_line - at.start_line)
          args = ["self", scope.inspect, name.inspect, "nil", "nil", place.path, at.start_line.to_s]
          Edit.new(at.start_offset, at.end_offset, "::Fluxpinel.eval_with(#{args.join(', ')}#{lines})", what, nil)
        end
      end
    end
  end
end
