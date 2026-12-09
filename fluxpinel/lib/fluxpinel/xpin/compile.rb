# compile.rb -- xpin compile: one binary from a Ruby file.
#
#   xpin compile [--with-irb] FILE [-o OUT]
#
# spinel compiles FILE first. A program that spinel compiles is a binary
# of spinel alone, and the command adds nothing to it. When spinel refuses
# a place of the program (an `eval` of a String is one), the binary is the
# interpreter with the files of the program inside, and the interpreter
# runs all of the program. The command needs no spin.toml.
#
# --with-irb puts IRB in the binary with the interpreter (irb_libs.rb).
# The binary runs the program as it does with no IRB. With --irb as its
# first argument, it loads the program and opens IRB, as `irb -r
# ./FILE.rb` does. The option takes a program that spinel refuses: a
# program that spinel compiles has no interpreter for IRB, and the command
# fails for it.
#
# The steps of the binary with the interpreter:
#
#   1. spinel names each file that the program requires
#      (--dump-load-graph).
#   2. tools/embed_gen.rb of the kit writes the table of the files in the
#      binary: the Ruby files of the libraries, and the files of the
#      program under /@fluxpinel/app. With --with-irb, the libraries of
#      IRB are in the table too.
#   3. the C compiler makes the binary from the source of Fluxpinel, with
#      the table (FX_EMBED) and the main file of the program (FX_PROGRAM).
#
# The binary reads no file of the program and no file of the kit when it
# runs. The files of the steps are in a directory that the command
# removes.

require "fileutils"
require "rbconfig"
require "shellwords"
require "tmpdir"

module Fluxpinel
  module Xpin
    class Compile
      USAGE = "compile [--with-irb] FILE [-o OUT]"
      WITH_IRB = "--with-irb"
      # A line of spinel about a place of the program: `spinel: FILE:LINE:
      # TEXT` on its stderr (docs/limitations.md of spinel). FILE can have
      # a colon. Such a line is a place that spinel refuses, with two
      # exceptions: a warning, and a syntax error that spinel finds after
      # the parse. The count that spinel writes after the places is not
      # the sign of a refusal: spinel stops with no count at some places,
      # such as `binding` as an object.
      PLACE = /\Aspinel: (.+?:\d+): (.*)\z/
      WARNING = "warning: "
      SYNTAX_ERROR = "(SyntaxError)"

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = File.realpath(root)
      end

      def run(args)
        file, out, irb = arguments(args)
        raise Failure, "#{file} is not a file" unless File.file?(at(file))
        out ||= File.basename(file, ".rb")
        # spinel and the link write the binary over a file of that name
        if File.identical?(at(out), at(file))
          raise Failure, "#{out} is the Ruby file itself: give the binary another name with -o"
        end
        # the libraries of IRB, before the work of spinel: a kit with no
        # library fails at once
        libs = irb ? IrbLibs.new(@kit) : nil
        Dir.mktmpdir("xpin-compile") do |work|
          @work = work
          @log = File.join(work, "build.log")
          if libs
            # the binary of spinel alone is not the result: it stays in
            # the directory of the work
            if native(file, File.join(work, "native"), show: false)
              raise Failure, "spinel compiles #{file} with no interpreter, and IRB needs the interpreter: " \
                             "#{WITH_IRB} takes a program that spinel refuses"
            end
          elsif native(file, out)
            return 0
          end
          start = now
          with_interpreter(file, out, libs)
          say "built #{out} with the interpreter#{' and IRB' if libs} in #{format('%.1f s', now - start)}"
        end
        0
      end

      private

      # The path of a name that the user gave, from the directory of the
      # user. A `..` stays in the path: the system resolves it after the
      # links, as it does for spinel. File.expand_path drops a `..` with
      # the name before it, and a link before a `..` then gives another
      # file.
      def at(name)
        name.start_with?("/") ? name : File.join(@root, name)
      end

      def arguments(args)
        rest = args.dup
        out = nil
        if (i = rest.index("-o"))
          out = rest[i + 1]
          raise Failure, "-o needs the name of the binary (#{@prog} #{USAGE})" if out.nil?
          rest.slice!(i, 2)
        end
        irb = !rest.delete(WITH_IRB).nil?
        option = rest.find { |a| a.start_with?("-") }
        raise Failure, "compile has no option #{option} (#{@prog} #{USAGE})" if option
        raise Failure, "compile takes one file (#{@prog} #{USAGE})" unless rest.size == 1
        [rest.first, out, irb]
      end

      # spinel alone. true when it made the binary. When it refuses a
      # place, the lines of the places go to the user, as the reason for
      # the interpreter. Any other failure (a syntax error, a failure of
      # the C compiler) is the failure of the command, with the output of
      # spinel. A syntax error is a failure with the interpreter too, so
      # one such place is enough for the failure. With show false, the
      # lines of a compile that works stay out: they name a binary that
      # is not the result.
      def native(file, out, show: true)
        text = File.join(@work, "spinel.out")
        ok = system("cd #{@root.shellescape} && #{[@kit.spinel, file, '-o', out].shelljoin} > #{text.shellescape} 2>&1")
        lines = File.readlines(text, chomp: true)
        if ok
          lines.each { |l| $stderr.puts l } if show
          return true
        end
        places = lines.filter_map { |l| l.match(PLACE)&.captures }.reject { |_, why| why.start_with?(WARNING) }
        if places.empty? || places.any? { |_, why| why.end_with?(SYNTAX_ERROR) }
          lines.each { |l| $stderr.puts l }
          raise Failure, "spinel failed on #{file}"
        end
        refused = places.map { |place, why| "#{place}: #{why.sub(/: node \d+ \(.*\z/, '')}" }
        refused.each { |l| $stderr.puts "#{@prog}: #{l}" }
        say "spinel does not compile #{refused.size == 1 ? 'that place' : 'those places'}, " \
            "so the interpreter goes in the binary"
        false
      end

      # libs: the libraries of IRB for the binary (IrbLibs), or nil. Their
      # files follow the files of the program, after --file of the tool.
      def with_interpreter(file, out, libs)
        File.write(@log, "")
        graph = File.join(@work, "load.graph")
        sh([@kit.spinel, file, "--dump-load-graph"].shelljoin + " > #{graph.shellescape}")
        program = Program.new(@kit, File.realpath(at(file)), File.read(graph))
        tool("embed_gen.rb", *program.table, *libs&.pairs, to: "embed.inc")
        fresh(out) { |path| link(program, file, path, libs) }
      end

      # Gives a path for the link, and then gives the binary its name in
      # one step. The path is in a new directory next to the binary, so
      # the link writes over no file of the user: a name such as OUT.tmp
      # can be the Ruby file.
      def fresh(out)
        binary = at(out)
        Dir.mktmpdir("xpin-compile", File.dirname(binary)) do |dir|
          path = File.join(dir, "binary")
          yield path
          File.rename(path, binary)
        end
      rescue SystemCallError => e
        # the reason alone: the text after it names the new directory
        raise Failure, "cannot write the binary #{out}: #{e.message.sub(/ @ .*\z/m, '')}"
      end

      # The binary: Fluxpinel with the table of the files of the program
      # (program.rb). name is the path of the main file as the user gave
      # it. libs: the libraries of IRB in the table, or nil.
      def link(program, name, binary, libs)
        env = { "CPATH" => @kit.cpath, "LIBRARY_PATH" => @kit.library_path }.reject { |_, v| v.empty? }
        line = [
          *env.map { |key, value| "#{key}=#{value.shellescape}" },
          @kit.cc, "-I#{@work.shellescape}", @kit.cflags, *program.defines(name), *libs&.define,
          @kit.flags_of(@kit.off_flags), "-o #{binary.shellescape}", "#{@kit.src.shellescape}/main.c",
          @kit.flags_of(@kit.native_flags), @kit.libs
        ]
        sh(line.reject(&:empty?).join(" "))
      end

      def now
        Process.clock_gettime(Process::CLOCK_MONOTONIC)
      end

      def say(text)
        $stderr.puts "#{@prog}: #{text}"
      end

      # Runs a line of the shell in the directory of the user, with its
      # output in the log. A failure shows the end of the log.
      def sh(line)
        File.write(@log, "$ #{line}\n", mode: "a")
        return if system("cd #{@root.shellescape} && { #{line}; } >> #{@log.shellescape} 2>&1")
        tail = File.readlines(@log).last(30).join
        raise Failure, "the build failed. The end of its log:\n#{tail}"
      end

      # a tool of the kit, which this interpreter runs
      def tool(name, *args, to:)
        sh([RbConfig.ruby, File.join(@kit.tools, name), *args].shelljoin + " > " + File.join(@work, to).shellescape)
      end
    end
  end
end
