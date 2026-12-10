# compile.rb -- xpin compile: one binary from a Ruby file.
#
#   xpin compile FILE [-o OUT]
#
# spinel compiles FILE first. A program that spinel compiles is a binary
# of spinel alone, and the command adds nothing to it. When spinel refuses
# a place of the program (an `eval` of a String is one), the binary is the
# interpreter with the files of the program inside, and the interpreter
# runs all of the program. The command needs no spin.toml.
#
# The steps of the binary with the interpreter:
#
#   1. spinel names each file that the program requires
#      (--dump-load-graph).
#   2. tools/embed_gen.rb of the kit writes the table of the files in the
#      binary: the Ruby files of the libraries, and the files of the
#      program under /@fluxpinel/app.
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
      USAGE = "compile FILE [-o OUT]"
      # the name of the program in the binary: /@fluxpinel/app/...
      APP = "app"
      EMBED_ROOT = "/@fluxpinel"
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
        file, out = arguments(args)
        raise Failure, "#{file} is not a file" unless File.file?(at(file))
        out ||= File.basename(file, ".rb")
        # spinel and the link write the binary over a file of that name
        if File.identical?(at(out), at(file))
          raise Failure, "#{out} is the Ruby file itself: give the binary another name with -o"
        end
        Dir.mktmpdir("xpin-compile") do |work|
          @work = work
          @log = File.join(work, "build.log")
          return 0 if native(file, out)
          start = now
          with_interpreter(file, out)
          say "built #{out} with the interpreter in #{format('%.1f s', now - start)}"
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
        option = rest.find { |a| a.start_with?("-") }
        raise Failure, "compile has no option #{option} (#{@prog} #{USAGE})" if option
        raise Failure, "compile takes one file (#{@prog} #{USAGE})" unless rest.size == 1
        [rest.first, out]
      end

      # spinel alone. true when it made the binary. When it refuses a
      # place, the lines of the places go to the user, as the reason for
      # the interpreter. Any other failure (a syntax error, a failure of
      # the C compiler) is the failure of the command, with the output of
      # spinel. A syntax error is a failure with the interpreter too, so
      # one such place is enough for the failure.
      def native(file, out)
        text = File.join(@work, "spinel.out")
        ok = system("cd #{@root.shellescape} && #{[@kit.spinel, file, '-o', out].shelljoin} > #{text.shellescape} 2>&1")
        lines = File.readlines(text, chomp: true)
        if ok
          lines.each { |l| $stderr.puts l }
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

      def with_interpreter(file, out)
        File.write(@log, "")
        main = File.realpath(at(file))
        files = sources(file, main)
        base = base_of(files)
        pairs = files.flat_map { |f| ["#{APP}/#{f.delete_prefix(base)}", f] }
        tool("embed_gen.rb", "packages=#{@kit.packages}", "builtins=#{@kit.builtins}", "lib=#{@kit.lib}",
             "--file", *pairs, to: "embed.inc")
        fresh(out) { |path| link("#{EMBED_ROOT}/#{APP}/#{main.delete_prefix(base)}", file, path) }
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

      # The files of the program, as real paths: the main file and each
      # file that it requires, as spinel resolves the requires
      # (--dump-load-graph: a line `file N PATH` for each one). The list is
      # from the requires alone, so a file that only an `eval` uses is in
      # it. A library of spinel is not a file of the program: the binary
      # has the Ruby files of the libraries on its own.
      def sources(file, main)
        graph = File.join(@work, "load.graph")
        sh([@kit.spinel, file, "--dump-load-graph"].shelljoin + " > #{graph.shellescape}")
        libraries = [@kit.packages, @kit.builtins, @kit.lib, @kit.kernel]
                    .select { |d| File.directory?(d) }.map { |d| File.realpath(d) + "/" }
        found = File.readlines(graph, chomp: true).filter_map { |l| l[/\Afile \d+ (.+)\z/, 1] }
                    .select { |f| File.file?(f) }.map { |f| File.realpath(f) }
        ([main] + found.reject { |f| libraries.any? { |d| f.start_with?(d) } }).uniq.sort
      end

      # the directory that holds each file, with its last /
      def base_of(files)
        dir = File.dirname(files.first)
        dir = File.dirname(dir) until dir == "/" || files.all? { |f| f.start_with?(dir + "/") }
        dir == "/" ? dir : dir + "/"
      end

      # The binary: Fluxpinel with the table of the files. The paths of the
      # libraries are those of the table, so the binary reads no file of
      # the kit, and it has no build kit of its own.
      def link(program, name, binary)
        env = { "CPATH" => @kit.cpath, "LIBRARY_PATH" => @kit.library_path }.reject { |_, v| v.empty? }
        dirs = { "FX_PACKAGES_DIR" => "packages", "FX_BUILTINS_DIR" => "builtins", "FX_LIB_DIR" => "lib" }
        line = [
          *env.map { |key, value| "#{key}=#{value.shellescape}" },
          @kit.cc, "-I#{@work.shellescape}", @kit.cflags,
          *dirs.flat_map { |macro, dir| ["-U#{macro}", define(macro, "#{EMBED_ROOT}/#{dir}")] },
          "-UFX_KIT_CONF", "-DFX_EMBED", define("FX_PROGRAM", program), define("FX_PROGRAM_NAME", name),
          @kit.flags_of(@kit.off_flags), "-o #{binary.shellescape}", "#{@kit.src.shellescape}/main.c",
          @kit.flags_of(@kit.native_flags), @kit.libs
        ]
        sh(line.reject(&:empty?).join(" "))
      end

      # -DNAME="text", for the shell
      def define(name, text)
        "-D#{name}=#{text.inspect}".shellescape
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
