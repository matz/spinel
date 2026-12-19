# loaded.rb -- the classes of the files that the interpreter loads when
# the program runs.
#
# An autoload of a path of the run loads a file that spinel does not
# compile (rules/autoload.rb). A constant of such a file with a value of a
# builtin class (a Regexp, a String, an Array) is the same on the two
# sides: the compiled part reads it through the interpreter
# (undefined.rb). A class or a module of such a file is not. The
# interpreter alone has it, and the compiled part does not make an object
# of it and calls no method of it. spinel warns of some reads of such a
# class and of no other (a superclass, the receiver of `new` as a bare
# name), so its warnings do not find them.
#
# The path of the autoload is not known here. The files that it can load
# are the Ruby files of the lib directories of the gems that spinel does
# not compile. This file names the classes and modules that those files
# define and that no compiled file defines, and the first read of such a
# name in a compiled file. A program with such a read has no choice
# (select.rb).
#
# A class is one of the compiled part when a compiled file defines the
# same path (`Words::Base`): a file that opens it again defines no class.
# Nor does a file that opens a class of Ruby again at the top level
# (`class String`), which the Ruby of the build has as a constant of
# Object. A read is one of such a class by its last name (`Base`), so a
# read of a class of the same name in another module counts too.

require "prism"

module Fluxpinel
  module Xpin
    module Select
      module Loaded
        READS = [Prism::ConstantReadNode, Prism::ConstantPathNode].freeze

        # The first read in a compiled file of a class of the other files:
        # the file, the line and the name, or nil. compiled, others: the
        # paths of the files. A file that Prism does not parse has no
        # class and no read.
        def self.read(compiled, others)
          trees = compiled.to_h { |file| [file, parse(file)] }
          own = trees.values.compact.flat_map { |root| classes(root) }
          full = others.flat_map { |file| (root = parse(file)) ? classes(root) : [] }.uniq - own
          # a class of Ruby that a file opens again at the top level
          full.reject! { |name| !name.include?("::") && Object.const_defined?(name) }
          names = full.map { |name| name.split("::").last }.uniq
          return nil if names.empty?
          trees.each do |file, root|
            next if root.nil?
            node = find(root, names)
            return [file, node.location.start_line, node.name.to_s] if node
          end
          nil
        end

        def self.parse(file)
          result = Prism.parse(File.binread(file))
          result.errors.empty? ? result.value : nil
        end

        # the calls that make a class or a module: `Struct.new`, and so on
        MAKERS = { Struct: :new, Class: :new, Module: :new, Data: :define }.freeze

        # The classes and modules that a file defines, by their paths from
        # the top level (`Words::Base`): a `class` or a `module`, and a
        # constant with a value of `Struct.new`, `Class.new`, `Module.new`
        # or `Data.define`. scope: the names of the classes and modules
        # around the node. A name with a path that the text does not tell
        # (`self::Base`) is taken as one of the top level.
        def self.classes(node, scope = [], found = [])
          inner = scope
          if definition?(node)
            inner = path_of(node.constant_path, scope)
            found << inner.join("::")
          elsif node.is_a?(Prism::ConstantWriteNode) && maker?(node.value)
            found << (scope + [node.name.to_s]).join("::")
          elsif node.is_a?(Prism::ConstantPathWriteNode) && maker?(node.value)
            found << path_of(node.target, scope).join("::")
          end
          node.compact_child_nodes.each { |child| classes(child, inner, found) }
          found
        end

        def self.definition?(node) = node.is_a?(Prism::ClassNode) || node.is_a?(Prism::ModuleNode)

        # the names of a constant path, from the top level
        def self.path_of(node, scope)
          names = []
          while node.is_a?(Prism::ConstantPathNode)
            names.unshift(node.name.to_s)
            return names if node.parent.nil?
            node = node.parent
          end
          return names unless node.is_a?(Prism::ConstantReadNode)
          scope + [node.name.to_s] + names
        end

        def self.maker?(value)
          return false unless value.is_a?(Prism::CallNode) && READS.include?(value.receiver.class)
          MAKERS[value.receiver.name] == value.name
        end

        # The first read of one of the names. The name of a class or of a
        # module in its definition is no read. Nor is a module before
        # the `::` of a path (`Words` in `Words::LIST`): the read of the
        # path goes to the interpreter as a whole (undefined.rb).
        def self.find(node, names)
          return node if READS.include?(node.class) && names.include?(node.name.to_s)
          node.compact_child_nodes.each do |child|
            next if definition?(node) && child.equal?(node.constant_path)
            next if node.is_a?(Prism::ConstantPathNode) && child.equal?(node.parent) && READS.include?(child.class)
            found = find(child, names)
            return found if found
          end
          nil
        end
      end
    end
  end
end
