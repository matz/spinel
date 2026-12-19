# table.rb -- the classes of the table that the interpreter calls.
#
# The native part of a binary has a table of the methods of its classes
# (`--ext-class` of spinel, docs/design.md, section 3.6). The interpreter
# calls a method of the native part through the table, and through no
# other way. The build asks for the table of all classes (`all`). Each
# public method of the table is then a root of the program for spinel, so
# spinel also compiles a method that the program does not call, and it
# can refuse a place of such a method.
#
# The user can name the classes of the table (`xpin compile --select
# --ext-class A,B`). The interpreter then calls the methods of those
# classes only: a call of a method of another class of the native part
# fails when the binary runs. The build does not choose such a list
# itself, as it does not know what the code of the interpreter calls.
#
# When the choice ends at a refusal with no rule, this file gives the
# list that the build tries once and tells the user: the class or the
# module around each place that the interpreter runs. The code of such a
# place has that class as its self or as its scope.

require "prism"

module Fluxpinel
  module Xpin
    module Select
      module Table
        NAME = /\A[A-Z]\w*(::[A-Z]\w*)*\z/

        # The names of a list of the user ("A,B::C"), or nil for a list
        # with a word that is no name of a class.
        def self.names(list)
          names = list.split(",", -1)
          names.empty? || !names.all?(NAME) ? nil : names.uniq
        end

        # The class or the module around each part, by its path from the
        # top level. A part at the top level of a file has none.
        def self.around(parts)
          roots = Hash.new { |h, file| h[file] = Loaded.parse(file) }
          parts.filter_map { |part| (root = roots[part.file]) && scope_of(root, part.line, []) }.uniq.sort
        end

        # the path of the innermost class or module of a line, or nil
        def self.scope_of(node, line, scope)
          return nil unless node.location.start_line <= line && line <= node.location.end_line
          scope = Loaded.path_of(node.constant_path, scope) if Loaded.definition?(node)
          node.compact_child_nodes.each do |child|
            found = scope_of(child, line, scope)
            return found if found
          end
          Loaded.definition?(node) ? scope.join("::") : nil
        end
      end
    end
  end
end
