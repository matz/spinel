# eval_with.rb -- a node of the program as code that the interpreter runs.
#
# The text of the node becomes a String, and a call of the interpreter
# takes the place of the node (kernel/fluxpinel.rb of the kit):
#
#   ::Fluxpinel.eval_with(self, "Scope", "the text", ["a"], [a], PATH, LINE)
#
# The interpreter runs the text with the self of the place, with the
# classes and modules around the place for the constants, and with the
# locals that the text names. "Scope" has the path of each such class,
# the outermost first: "Outer Outer::Inner". The call has the lines of
# the node, so each line of the file keeps its number.
#
# A local goes to the interpreter as its value at the call, and the text
# has a local of its own from then on. A block in the text can run later,
# so the text and the place must not need one variable for the two:
#
# - the text writes no local of the place
# - no code of the place writes such a local after the call, or again
#   before a later run of the call (a loop, a block around the two, a
#   `redo` of the block of the local, a `retry` of the `begin` around)
#
# A value goes to the interpreter as it is. A local that the place gives
# a Proc of the compiled part stays out of the text.
#
# The text also must not need what the place alone has: the block of the
# method (`yield`, a block parameter), a parameter with no name of the
# block around (`_1`, `it`), the method itself (`super`, `return`), the
# last match (`$~`, `$1`), a global variable that the two sides do not
# share, a class variable, the visibility that a `private` with no
# argument gives the methods after it. A def, a class body and an
# assignment of a constant stay in the compiled part, where the rest of
# the program finds what they make. An assignment of an instance variable
# stays there too: a write from the interpreter raises for a value that
# does not fit the field of an object of the compiled part.
#
# The entry answers an Edit, or a Skip with the reason.

require "prism"
require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      module EvalWith
        # a node with locals of its own, which the code around does not see
        SCOPES = [Prism::DefNode, Prism::ClassNode, Prism::ModuleNode, Prism::SingletonClassNode].freeze
        # a node whose body can run later, and many times
        CLOSURES = [Prism::BlockNode, Prism::LambdaNode].freeze
        LOOPS = [Prism::WhileNode, Prism::UntilNode, Prism::ForNode].freeze
        WRITES = [Prism::LocalVariableWriteNode, Prism::LocalVariableOperatorWriteNode,
                  Prism::LocalVariableOrWriteNode, Prism::LocalVariableAndWriteNode,
                  Prism::LocalVariableTargetNode].freeze
        LOCALS = [Prism::LocalVariableReadNode, *WRITES].freeze
        JUMPS = { Prism::SuperNode => "super", Prism::ForwardingSuperNode => "super", Prism::ReturnNode => "return",
                  Prism::BreakNode => "break", Prism::NextNode => "next", Prism::RedoNode => "redo",
                  Prism::RetryNode => "retry" }.freeze
        MATCHES = [Prism::NumberedReferenceReadNode, Prism::BackReferenceReadNode].freeze
        # The global variables that the two sides share: the list of
        # fx_fill_state_visit (src/walk.c).
        SHARED = %w[$stdout $stderr $stdin $? $$ $0 $PROGRAM_NAME $LOAD_PATH $: $-I $LOADED_FEATURES $"].freeze
        # a call with no receiver, or on `self` or `Kernel`, that reads
        # the frame of the place
        FRAME = %i[binding local_variables eval].freeze
        # the same, for a call that is not in a block of the text
        FRAME_TOP = %i[block_given? iterator? __method__ __callee__].freeze
        # a call with no argument that gives the methods after it a
        # visibility
        VISIBILITY = %i[public private protected module_function].freeze

        # node: the node that the interpreter runs. place: its file
        # (Rules::Place). what and note: those of the Edit.
        def self.edit(node, place, what, note)
          above = place.locate.path(node)[0...-1]
          return Skip.new("a #{what} in the body of `class << self`") if above.any?(Prism::SingletonClassNode)
          scope = scope_of(above, place)
          return Skip.new("a #{what} in a class with a path in its name") if scope.nil?
          why = refused(node)
          return Skip.new("a #{what} with #{why}") if why
          names, written = locals_of(node)
          return Skip.new("a #{what} that writes the local #{written}") if written
          home = above.rindex { |n| SCOPES.include?(n.class) } || 0
          hidden = visibility(above[home], node)
          return Skip.new("a #{what} after a #{hidden} with no argument") if hidden
          why = shared(above[home..] + [node], names)
          return Skip.new("a #{what} with #{why}") if why
          at = node.location
          args = [
            "self", scope.inspect, literal(place.text(node)),
            names.empty? ? "nil" : "[#{names.map(&:inspect).join(', ')}]",
            names.empty? ? "nil" : "[#{names.join(', ')}]",
            place.path, at.start_line.to_s
          ]
          lines = "\n" * (at.end_line - at.start_line)
          Edit.new(at.start_offset, at.end_offset, "::Fluxpinel.eval_with(#{args.join(', ')}#{lines})", what, note)
        end

        # The call of the interpreter for a text that a rule wrote, in
        # the place of node, as Ruby text. names: the locals that the
        # text gets. values: the Ruby text of the value of each, which
        # the compiled part computes at the call. The rule answers for
        # what its text needs: no check of `refused` and `shared` runs
        # here. block: the Ruby text of a Proc or nil that the text gets
        # as its block (Fluxpinel.eval_with_block), or nil for a text
        # with no block. It answers the text, or a Skip with the reason.
        def self.call(node, place, text, names, values, what, block = nil)
          above = place.locate.path(node)[0...-1]
          return Skip.new("a #{what} in the body of `class << self`") if above.any?(Prism::SingletonClassNode)
          scope = scope_of(above, place)
          return Skip.new("a #{what} in a class with a path in its name") if scope.nil?
          args = ["self", scope.inspect, literal(text), "[#{names.map(&:inspect).join(', ')}]",
                  "[#{values.join(', ')}]", place.path, node.location.start_line.to_s]
          return "::Fluxpinel.eval_with(#{args.join(', ')})" if block.nil?
          "::Fluxpinel.eval_with_block(#{args.join(', ')}, #{block})"
        end

        # The paths from the top level of the classes and modules around
        # the place, the outermost first, with a space between two. nil
        # when the text of the file does not tell them.
        def self.scope_of(above, place)
          mods = above.select { |n| n.is_a?(Prism::ClassNode) || n.is_a?(Prism::ModuleNode) }
          return "Object" if mods.empty?
          # a path in the name of an inner class starts at a place that
          # the run decides
          return nil unless mods.drop(1).all? { |n| n.constant_path.is_a?(Prism::ConstantReadNode) }
          first = mods.first.constant_path
          return nil unless plain_path?(first)
          paths = [place.text(first).delete_prefix("::").delete(" \t\n")]
          mods.drop(1).each { |n| paths << "#{paths.last}::#{n.constant_path.name}" }
          paths.join(" ")
        end

        # The call with no argument that gives the node a visibility
        # that is not public, or nil. Such a call is the last one before
        # the node in the body of the class or module of the node. A
        # `public` counts when it is a statement of that body: one under
        # a condition or in a block does not always run.
        def self.visibility(scope, node)
          return nil unless scope.is_a?(Prism::ClassNode) || scope.is_a?(Prism::ModuleNode)
          top = scope.body.is_a?(Prism::StatementsNode) ? scope.body.body : []
          last = nil
          calls(scope) do |n|
            next unless VISIBILITY.include?(n.name) && n.receiver.nil? && n.arguments.nil? && n.block.nil?
            next if n.name == :public && top.none? { |s| s.equal?(n) }
            next unless n.location.start_offset < node.location.start_offset
            last = n if last.nil? || last.location.start_offset < n.location.start_offset
          end
          last.nil? || last.name == :public ? nil : last.name.to_s
        end

        # each call of a scope, but those of a scope in it
        def self.calls(scope, &block)
          scope.compact_child_nodes.each do |child|
            next if SCOPES.include?(child.class)
            block.call(child) if child.is_a?(Prism::CallNode)
            calls(child, &block)
          end
        end

        # `A`, `A::B` or `::A::B`
        def self.plain_path?(node)
          return true if node.is_a?(Prism::ConstantReadNode)
          node.is_a?(Prism::ConstantPathNode) && (node.parent.nil? || plain_path?(node.parent))
        end

        # the text as a String of one line
        def self.literal(text)
          utf8 = text.dup.force_encoding(Encoding::UTF_8)
          utf8.valid_encoding? ? utf8.inspect : text.b.dump
        end

        # each node of the text with the count of the blocks around it
        def self.each(node, level = 0, &block)
          block.call(node, level)
          inner = CLOSURES.include?(node.class) ? level + 1 : level
          node.compact_child_nodes.each { |child| each(child, inner, &block) }
        end

        # what the text needs that the interpreter does not have, or nil
        def self.refused(node)
          each(node) do |n, level|
            name = n.class.name.delete_prefix("Prism::")
            return "a def or a class body in it" if SCOPES.include?(n.class)
            return "a yield in it" if n.is_a?(Prism::YieldNode)
            return "the parameter #{n.name} of the block around it" if numbered?(n) && n.depth >= level
            return "the parameter it of the block around it" if n.is_a?(Prism::ItLocalVariableReadNode) && level.zero?
            return "a #{JUMPS[n.class]} of the method around it" if JUMPS.key?(n.class) && level.zero?
            return "a variable of the last match in it" if MATCHES.include?(n.class)
            return "the global variable #{n.name} in it" if name.start_with?("GlobalVariable") && !SHARED.include?(n.name.to_s)
            return "the class variable #{n.name} in it" if name.start_with?("ClassVariable")
            return "an assignment of #{n.name} in it" if name.match?(/\AInstanceVariable.*(Write|Target)Node\z/)
            return "an assignment of a constant in it" if name.match?(/\AConstant.*(Write|Target)Node\z/)
            return "a heredoc in it" if n.respond_to?(:opening) && n.opening.to_s.start_with?("<<")
            return "an argument with no name in it" if anonymous?(n)
            next unless n.is_a?(Prism::CallNode) && frame_receiver?(n.receiver)
            return "a call of #{n.name} in it" if FRAME.include?(n.name) || (FRAME_TOP.include?(n.name) && level.zero?)
          end
          nil
        end

        # `_1` to `_9`: a local that only the block around it gives
        def self.numbered?(node)
          node.is_a?(Prism::LocalVariableReadNode) && node.name.to_s.match?(/\A_[1-9]\z/)
        end

        # The receiver of a call that reads the frame of its caller:
        # none, `self`, `Kernel` or `::Kernel`.
        def self.frame_receiver?(recv)
          return true if recv.nil? || recv.is_a?(Prism::SelfNode)
          return recv.name == :Kernel if recv.is_a?(Prism::ConstantReadNode)
          recv.is_a?(Prism::ConstantPathNode) && recv.parent.nil? && recv.name == :Kernel
        end

        # `...`, `*`, `**` or `&` that passes an argument of the method on
        def self.anonymous?(node)
          case node
          when Prism::ForwardingArgumentsNode then true
          when Prism::SplatNode, Prism::BlockArgumentNode then node.expression.nil?
          when Prism::AssocSplatNode then node.value.nil?
          else false
          end
        end

        # The names of the locals of the place that the text names, and
        # the first one that the text writes (or nil). A local of a block
        # of the text is no local of the place: the depth of a node tells
        # the two apart.
        def self.locals_of(node)
          names = []
          written = nil
          each(node) do |n, level|
            next unless LOCALS.include?(n.class) && n.depth >= level
            names << n.name.to_s
            written ||= n.name.to_s if WRITES.include?(n.class)
          end
          [names.uniq, written]
        end

        # Why the text cannot have its own locals of the names, or nil.
        # path: the nodes from the scope of the place (a def, a class
        # body or the program) down to the node.
        def self.shared(path, names)
          return nil if names.empty?
          node = path.last
          writes(path.first, node) do |w, above|
            name = w.name.to_s
            if w.is_a?(Prism::BlockParameterNode)
              return "the block parameter #{name} in it" if names.include?(name)
              next
            end
            next unless names.include?(name)
            return "the local #{name} that is a Proc of the compiled part" if proc?(w, path.first)
            return "the local #{name} that the assignment around it writes" if path.any? { |n| n.equal?(w) }
            later = above.find { |n| CLOSURES.include?(n.class) && path.none? { |p| p.equal?(n) } }
            return "the local #{name} that a block writes" if later
            common = 0
            common += 1 while common < above.size && above[common].equal?(path[common])
            again = above.first(common).find { |n| again?(n, name.to_sym) }
            return "the local #{name} that a loop or a block around it writes again" if again
            next if w.location.start_offset < node.location.start_offset
            next if other_branch?(path, above, common)
            return "the local #{name} that the code after it writes"
          end
          nil
        end

        # The code of the node runs again with the same local of the
        # name: a loop, a `begin` with a `retry`, or a block. A block
        # with the local as its own has a new one for each run, but a
        # `redo` runs it again with the same one.
        def self.again?(node, name)
          return true if LOOPS.include?(node.class)
          return has?(node.rescue_clause, Prism::RetryNode) if node.is_a?(Prism::BeginNode)
          CLOSURES.include?(node.class) && (!node.locals.include?(name) || has?(node, Prism::RedoNode))
        end

        # A node of the class is in the node, and in no scope in it. A
        # `retry` in a `rescue` of a `begin` in the node is one of that
        # `begin`, and does not count.
        def self.has?(node, klass)
          return false if node.nil?
          node.compact_child_nodes.each do |child|
            next if SCOPES.include?(child.class)
            next if klass == Prism::RetryNode && node.is_a?(Prism::BeginNode) && child.is_a?(Prism::RescueNode)
            return true if child.is_a?(klass) || has?(child, klass)
          end
          false
        end

        # The write gives the local a Proc or a Method that the text of
        # the file shows: `-> { }`, `proc { }`, `lambda { }`, `Proc.new
        # { }` or `method(:name)`, or a local of the scope with such a
        # write or that is a block parameter. The interpreter does not
        # call such a value of the compiled part. seen has the locals
        # whose writes one question looks at already: each one once.
        def self.proc?(write, scope, seen = {})
          return true if write.is_a?(Prism::BlockParameterNode)
          value = write.respond_to?(:value) ? write.value : nil
          return true if value.is_a?(Prism::LambdaNode)
          if value.is_a?(Prism::LocalVariableReadNode)
            from = value.name
            return false if seen[from]
            seen[from] = true
            writes(scope, nil) { |w, _| return true if w.name == from && proc?(w, scope, seen) }
            return false
          end
          return false unless value.is_a?(Prism::CallNode)
          return %i[proc lambda method].include?(value.name) if value.receiver.nil?
          value.name == :new && value.receiver.is_a?(Prism::ConstantReadNode) && value.receiver.name == :Proc
        end

        # Each write of a local in a scope, but those of the node, with
        # the nodes from the scope down to the write. A block parameter
        # (`&blk`) is one such node: its value is a Proc of the place.
        def self.writes(scope, node, above = [], &block)
          scope.compact_child_nodes.each do |child|
            next if child.equal?(node) || SCOPES.include?(child.class)
            here = above + [scope]
            block.call(child, here) if WRITES.include?(child.class) || child.is_a?(Prism::BlockParameterNode)
            writes(child, node, here, &block)
          end
        end

        # The write is in another branch of the `if` or `case` that has
        # the node, so one run of the scope does not reach the two.
        # common: the count of the nodes that are above the two.
        def self.other_branch?(path, above, common)
          fork = path[common - 1]
          mine = path[common]
          other = above[common]
          return false if other.nil?
          case fork
          when Prism::IfNode, Prism::UnlessNode
            !mine.equal?(fork.predicate) && !other.equal?(fork.predicate)
          when Prism::CaseNode, Prism::CaseMatchNode
            # the node is in the body of its branch: a condition of a
            # branch runs before the conditions of the later ones
            !mine.equal?(fork.predicate) && mine.respond_to?(:statements) && path[common + 1].equal?(mine.statements)
          else
            false
          end
        end
      end
    end
  end
end
