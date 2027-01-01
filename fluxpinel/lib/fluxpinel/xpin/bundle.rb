# bundle.rb -- `xpin bundle`: writes .bundle/spinel.require beside the
# Gemfile for Bundler.require (lib/bundler/require_file.rb). CRuby's Bundler
# reads the Gemfile, in the ruby of PATH. The old file goes first, so a run
# that stops leaves none. The new file has the time of the Gemfile that was
# read, so a later edit is newer.
#
# It stops at a form whose gems can change while the Gemfile does not:
# gemspec, eval_gemfile, env, and a gem that an environment variable decides.
# The text of the Gemfile is checked before the Gemfile runs; the check is
# not complete.

require_relative "../../bundler/require_file"

module Fluxpinel
  module Xpin
    class Bundle
      SCRIPT = <<~'RUBY'
        abort "xpin bundle: the ruby of PATH is not CRuby" unless RUBY_ENGINE == "ruby"
        require "bundler"
        require "fileutils"

        def stop(form) = abort("xpin bundle: #{form} is not supported: the gems can change while the Gemfile does not")

        # The options of a gem, and the calls with a block around it, that change
        # what the file says.
        OF_THE_LIST = %w[group groups platform platforms install_if require].freeze

        def reads_env?(node, tainted)
          case node
          when nil then false
          when Prism::ConstantReadNode then node.name == :ENV || tainted.include?(node.name)
          when Prism::ConstantPathNode
            node.parent && reads_env?(node.parent, tainted) || tainted.include?(node.name) || !node.parent && node.name == :ENV
          when Prism::LocalVariableReadNode, Prism::InstanceVariableReadNode, Prism::GlobalVariableReadNode
            tainted.include?(node.name)
          else node.compact_child_nodes.any? { |child| reads_env?(child, tainted) }
          end
        end

        # A block or a loop: a next or a break in it leaves it alone.
        def inner?(node)
          node.is_a?(Prism::BlockNode) || node.is_a?(Prism::WhileNode) || node.is_a?(Prism::UntilNode) || node.is_a?(Prism::ForNode)
        end

        # A return in node, or a next or break that leaves what is around it.
        def leaves?(node, inner = false)
          case node
          when Prism::ReturnNode then true
          when Prism::NextNode, Prism::BreakNode then !inner
          when Prism::DefNode, Prism::LambdaNode then false
          else
            inner ||= inner?(node)
            node.compact_child_nodes.any? { |child| leaves?(child, inner) }
          end
        end

        # The parts of a statement that decide whether the rest of it runs.
        def conditions_of(node)
          case node
          when Prism::IfNode, Prism::UnlessNode, Prism::WhileNode, Prism::UntilNode then [node.predicate]
          when Prism::AndNode, Prism::OrNode then [node.left]
          when Prism::CaseNode, Prism::CaseMatchNode
            [node.predicate, *node.conditions.flat_map { |w| w.is_a?(Prism::InNode) ? [w.pattern] : w.conditions }].compact
          else []
          end
        end

        # Whether node has, at any depth, a condition that reads ENV and leaves.
        def env_leave?(node, tainted, inner = false)
          return false if node.is_a?(Prism::DefNode) || node.is_a?(Prism::LambdaNode)
          return true if conditions_of(node).any? { |part| reads_env?(part, tainted) } && leaves?(node, inner)
          inner ||= inner?(node)
          node.compact_child_nodes.any? { |child| env_leave?(child, tainted, inner) }
        end

        # What in the Gemfile can change its gems, or nil: a call of gemspec,
        # eval_gemfile or env; a gem call in a branch or block whose condition reads
        # ENV, or after a return, next or break under such a condition, or one whose
        # name or option of the file reads it. tainted has the variables and
        # constants that are set from ENV or changed under such a condition.
        def changing_form(node, tainted, decided = false)
          reads = ->(part) { reads_env?(part, tainted) }
          case node
          when Prism::StatementsNode
            node.body.each do |child|
              form = changing_form(child, tainted, decided)
              return form if form
              decided ||= env_leave?(child, tainted)
            end
            return nil
          when Prism::MultiWriteNode
            [*node.lefts, *node.rights].each { |t| tainted << t.name if t.respond_to?(:name) } if decided || reads.(node.value)
          when ->(n) { n.class.name.match?(/(Variable|Constant|ConstantPath)(Or|And|Operator)?WriteNode\z/) }
            tainted << (node.respond_to?(:target) ? node.target : node).name if decided || reads.(node.value)
          when Prism::ForNode then decided ||= reads.(node.collection)
          when Prism::CallNode
            args = node.arguments&.arguments || []
            list = node.receiver
            own = !list || list.is_a?(Prism::SelfNode)
            return node.name.to_s if own && %i[gemspec eval_gemfile env].include?(node.name)
            if decided && %i[<< push concat unshift []= delete clear].include?(node.name) &&
               (list.is_a?(Prism::LocalVariableReadNode) || list.is_a?(Prism::ConstantReadNode))
              tainted << list.name
            end
            if node.name == :gem && own
              options = args.grep(Prism::KeywordHashNode).concat(args.grep(Prism::HashNode))
                            .flat_map { |hash| hash.elements.grep(Prism::AssocNode) }
              of_the_list = options.select do |o|
                (o.key.is_a?(Prism::SymbolNode) || o.key.is_a?(Prism::StringNode)) && OF_THE_LIST.include?(o.key.unescaped)
              end
              if decided || reads.(args.first) || of_the_list.any? { |o| reads.(o.value) }
                return "a gem that an environment variable decides (Gemfile line #{node.location.start_line})"
              end
            end
            if node.block.is_a?(Prism::BlockNode)
              decided ||= reads.(node.receiver) || (OF_THE_LIST.include?(node.name.to_s) && args.any?(&reads))
            end
          else
            decided ||= conditions_of(node).any?(&reads)
          end
          node.compact_child_nodes.each do |child|
            form = changing_form(child, tainted, decided)
            return form if form
          end
          nil
        end

        begin
          gemfile = Bundler.default_gemfile.to_s
          abort "xpin bundle: #{gemfile} not found" unless File.file?(gemfile)
          file = File.join(File.dirname(gemfile), ".bundle", "spinel.require")
          begin
            File.delete(file)
          rescue Errno::ENOENT, Errno::ENOTDIR
          rescue SystemCallError => e
            abort "xpin bundle: #{file} of an earlier run cannot be removed, delete it by hand: #{e.message}"
          end
          if File.basename(gemfile).match?(/[\r\n]/)
            abort "xpin bundle: the name of #{gemfile.inspect} has a line break, which has no place in the file"
          end
          read = [File.mtime(gemfile), File.binread(gemfile)]
          # (after the old file is gone: a ruby with no prism leaves none)
          begin
            require "prism"
          rescue LoadError => e
            abort "xpin bundle: the ruby of PATH cannot load prism (#{e.message}): run `gem install prism`"
          end
          # (a Gemfile with a syntax error: Bundler's error names it)
          text = Prism.parse_file(gemfile)
          form = text.success? && changing_form(text.value, [])
          stop(form) if form
          dsl = Bundler::Dsl.new
          def dsl.gemspec(*) = stop("gemspec")
          def dsl.env(*) = stop("env")
          dsl.singleton_class.prepend(Module.new do
            def eval_gemfile(*)
              stop("eval_gemfile") if @fx_read
              @fx_read = true
              super
            end
          end)
          begin
            dsl.eval_gemfile(gemfile)
          rescue SystemExit => e
            raise unless e.success?
            abort "xpin bundle: the Gemfile called exit, so no file is written"
          end
          lines = dsl.dependencies.select(&:should_include?).map do |dep|
            files = dep.autorequire&.map { |file| file == true ? dep.name : file.to_s }
            if files&.any? { |file| !file.valid_encoding? || ["", "true", "false"].include?(file) || file.match?(/[,\t\r\n]/) }
              abort "xpin bundle: the require: of the gem #{dep.name} has no place in the file: #{files.inspect}"
            end
            if dep.groups.any? { |group| group.to_s.empty? || group.to_s.match?(/[,\t\r\n]/) }
              abort "xpin bundle: a group of the gem #{dep.name} has no place in the file: #{dep.groups.inspect}"
            end
            value = files.nil? ? "true" : files.empty? ? "false" : files.join(",")
            "#{dep.name}\t#{dep.groups.join(",")}\t#{value}\n"
          end
          FileUtils.mkdir_p(File.dirname(file))
          # (the file is UTF-8, whatever the encoding of the Gemfile)
          text = "#{ARGV[0]} #{File.basename(gemfile)}\n".b << lines.map { |line| line.encode(Encoding::UTF_8).b }.join
          unless text.force_encoding(Encoding::UTF_8).valid_encoding?
            abort "xpin bundle: a name in #{gemfile} is not UTF-8, so no file is written"
          end
          File.write("#{file}.#{Process.pid}", text)
          File.utime(read[0], read[0], "#{file}.#{Process.pid}")
          unless read == [File.mtime(gemfile), File.binread(gemfile)]
            File.delete("#{file}.#{Process.pid}")
            abort "xpin bundle: #{gemfile} changed while it was read: run `xpin bundle` again"
          end
          File.rename("#{file}.#{Process.pid}", file)
          puts file
        rescue Bundler::BundlerError, SystemCallError, EncodingError => e
          FileUtils.rm_f("#{file}.#{Process.pid}") if file
          abort "xpin bundle: #{e.message}"
        end
      RUBY

      def run(args)
        raise Failure, "bundle takes no argument" unless args.empty?
        done = system("ruby", "-e", SCRIPT, ::Bundler::RequireFile::FORMAT)
        raise Failure, "bundle needs CRuby: there is no ruby on PATH" if done.nil?
        done ? 0 : 1
      end
    end
  end
end
