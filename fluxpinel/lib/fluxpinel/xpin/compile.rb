# compile.rb -- xpin compile: one binary from a Ruby file.
#
#   xpin compile [--select [--dry-run] [--rewritten DIR] [--ext-class A,B]] [--with-irb] FILE [-o OUT]
#
# spinel compiles FILE first. A program that spinel compiles is a binary
# of spinel alone, and the command adds nothing to it. When spinel refuses
# a place of the program (an `eval` of a String is one), the binary is the
# interpreter with the files of the program inside, and the interpreter
# runs all of the program. The command needs no spin.toml.
#
# With --select, the interpreter runs only the places that spinel refuses,
# and spinel compiles the rest of the program (select.rb). The command
# tells each such place. The binary is the interpreter with the program as
# its native part (native_part.rb): the top level of the program runs as
# native code, and calls the interpreter at each place. When a place has
# no rule of the choice, the binary is the one with no --select, and the
# command tells the reason. --rewritten DIR keeps the files that spinel
# compiled in the new directory DIR.
#
# The native part of such a binary has the Integer of the interpreter
# (--int-overflow promote), and spinel refuses with it another set of
# places. With --select, the command thus runs spinel alone once more with
# that option, before the choice. A program that spinel compiles so is a
# binary of spinel alone, with no interpreter.
#
# --dry-run tells the choice and makes no binary: the places that the
# interpreter runs, or the reason for no choice. Its lines are on stdout.
# The C compiler takes most of the time of a build, and it does not run:
# each run of spinel stops at the C source (-c).
#
# --with-irb puts IRB in the binary with the interpreter (irb_libs.rb).
# The binary runs the program as it does with no IRB. With --irb as its
# first argument, it loads the program and opens IRB, as `irb -r
# ./FILE.rb` does. The option takes a program that spinel refuses: a
# program that spinel compiles has no interpreter for IRB, and the command
# fails for it.
#
# A program can require a gem of RubyGems (gems.rb). The command finds the
# lib directory of each gem, and spinel takes it with -I. A gem that needs
# its files when the program runs (an autoload of a path of the run time,
# a read of __dir__) makes a binary in which the interpreter runs all of
# the program, and the files of the gems are in the table.
#
# With --select, such a gem goes to the choice too. The interpreter runs
# the autoload, and each read of a constant that the program defines
# nowhere (select/rules/autoload.rb, select/undefined.rb). The compiled
# part of the gem reads its own place as a path of this machine, and the
# command tells it: the binary needs the gem at that path when it runs.
#
# The interpreter calls the methods of the native part through a table of
# the classes, and the table has all classes of the program. spinel then
# also compiles the methods that the program does not call, and it can
# refuse a place of one. --ext-class A,B gives the table those classes
# only (select/table.rb). The interpreter then calls no method of another
# class of the native part: such a call fails when the binary runs. When
# the choice ends at a refusal with no rule, and spinel compiles the
# program with the table of the classes around the places for the
# interpreter, the command tells that list.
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
      USAGE = "compile [--select [--dry-run] [--rewritten DIR] [--ext-class A,B]] [--with-irb] FILE [-o OUT]"
      WITH_IRB = "--with-irb"
      EXT_CLASS = "--ext-class"
      SELECT = "--select"
      REWRITTEN = "--rewritten"
      DRY_RUN = "--dry-run"
      # the option of spinel for the Integer of a program, and the value
      # of spinel with no option
      OVERFLOW = "--int-overflow"
      SPINEL_OVERFLOW = "raise"
      # the option of spinel that stops it at the C source
      C_ONLY = "-c"

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = File.realpath(root)
      end

      def run(args)
        file, out, irb, select, rewritten, dry, @classes = arguments(args)
        @dry = dry
        @to = dry ? $stdout : $stderr
        raise Failure, "#{file} is not a file" unless File.file?(at(file))
        out ||= File.basename(file, ".rb")
        # spinel and the link write the binary over a file of that name
        if !dry && File.identical?(at(out), at(file))
          raise Failure, "#{out} is the Ruby file itself: give the binary another name with -o"
        end
        if rewritten && File.exist?(at(rewritten))
          raise Failure, "#{rewritten} is there: #{REWRITTEN} takes the name of a new directory"
        end
        # the libraries of IRB, before the work of spinel: a kit with no
        # library fails at once
        libs = irb ? IrbLibs.new(@kit) : nil
        Dir.mktmpdir("xpin-compile") do |work|
          @work = work
          @log = File.join(work, "build.log")
          # the gems of RubyGems that the program requires (gems.rb)
          @gems = Gems.new(@kit.spinel, @root, file)
          if (lock = @gems.unread_lock)
            say "the binary does not read #{lock}: it takes the newest versions of the gems"
          end
          places = @gems.deferred
          place = places.first
          if place && !select
            # spinel compiles the line, and its binary needs the files of
            # the gem on the machine there
            say "#{place.file}:#{place.line}: #{place.what}"
            say "the interpreter runs all of the program"
            start = now
            with_interpreter(file, out, libs)
            say "built #{out} with the interpreter#{' and IRB' if libs} in #{format('%.1f s', now - start)}"
            return 0
          end
          autoloads = place ? needs(file, places) : []
          said = nil
          # spinel compiles an autoload of a path of the run, and its
          # binary fails there: a program with one goes to the choice
          if autoloads.empty?
            # with IRB or --dry-run, the output of spinel alone is not the
            # result: it stays in the directory of the work
            said = libs || dry ? native(file, File.join(work, "native"), show: false) : native(file, out)
            if said.nil?
              machine_note
              if dry
                say "spinel compiles #{file}, and the binary has no interpreter"
                return 0
              end
              return 0 unless libs
              raise Failure, "spinel compiles #{file} with no interpreter, and IRB needs the interpreter: " \
                             "#{WITH_IRB} takes a program that spinel refuses"
            end
            # the interpreter has no place in a program that spinel
            # compiles with the Integer of the interpreter
            if select && as_interpreter(file, dry ? File.join(work, "native") : out, show: !dry)
              machine_note
              say "spinel compiles #{file} with #{OVERFLOW} #{@kit.overflow}, and the binary has no interpreter"
              return 0
            end
          end
          start = now
          # a place that spinel compiles to a raise is a refusal of the
          # choice, as the others: it has a rule (a `binding` for an
          # ERB), or it is the reason for no choice
          selection = select ? selected(file, out, rewritten, dry, autoloads) : nil
          if selection&.native?
            count = selection.parts.size
            places = count == 1 ? "that place" : "those #{count} places"
            machine_note
            say "the interpreter calls the methods of these classes only: #{@classes.join(', ')}" if @classes
            if dry
              say "spinel compiles the rest of the program, and the binary has the interpreter for #{places}"
            else
              say "built #{out} with the interpreter for #{places} in #{format('%.1f s', now - start)}"
            end
          else
            notice(said) if said
            say "the interpreter runs all of the program: #{selection.reason}" if selection
            if selection&.classes
              list = selection.classes.join(",")
              say "spinel compiles the program when the interpreter calls the methods of some classes only: " \
                  "#{EXT_CLASS} #{list} names the classes around the places for the interpreter"
            end
            return 0 if dry
            with_interpreter(file, out, libs)
            say "built #{out} with the interpreter#{' and IRB' if libs} in #{format('%.1f s', now - start)}"
          end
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
        rewritten = nil
        if (i = rest.index(REWRITTEN))
          rewritten = rest[i + 1]
          raise Failure, "#{REWRITTEN} needs the name of a directory (#{@prog} #{USAGE})" if rewritten.nil?
          rest.slice!(i, 2)
        end
        classes = nil
        if (i = rest.index(EXT_CLASS))
          classes = Select::Table.names(rest[i + 1].to_s)
          raise Failure, "#{EXT_CLASS} needs the names of classes, as A,B::C (#{@prog} #{USAGE})" if classes.nil?
          rest.slice!(i, 2)
        end
        irb = !rest.delete(WITH_IRB).nil?
        select = !rest.delete(SELECT).nil?
        dry = !rest.delete(DRY_RUN).nil?
        option = rest.find { |a| a.start_with?("-") }
        raise Failure, "compile has no option #{option} (#{@prog} #{USAGE})" if option
        raise Failure, "compile takes one file (#{@prog} #{USAGE})" unless rest.size == 1
        raise Failure, "#{REWRITTEN} goes with #{SELECT} (#{@prog} #{USAGE})" if rewritten && !select
        raise Failure, "#{DRY_RUN} goes with #{SELECT} (#{@prog} #{USAGE})" if dry && !select
        raise Failure, "#{EXT_CLASS} goes with #{SELECT} (#{@prog} #{USAGE})" if classes && !select
        raise Failure, "#{DRY_RUN} makes no binary, and takes no -o (#{@prog} #{USAGE})" if dry && out
        # a binary with IRB has the program as files for the interpreter
        raise Failure, "compile takes #{SELECT} or #{WITH_IRB}, and not the two (#{@prog} #{USAGE})" if select && irb
        [rest.first, out, irb, select, rewritten, dry, classes]
      end

      # --select with a gem that needs its files at the run (Gems#deferred).
      # It answers the lines with an autoload of a path of the run, as
      # pairs of a file and a line: the choice starts with them. The
      # compiled part reads the place of a file as a path of this machine,
      # and the command tells it for a binary with such a part
      # (machine_note). A file of a gem that the program does not require
      # has no such place. Nor has a line whose autoload spinel resolves
      # when it compiles.
      def needs(file, places)
        loaded = program_of(file).gem_files
        # spinel resolves an autoload of a path that it knows, and the
        # line then needs no file at the run: the graph has a site for it
        resolved = Select::Stage.resolved(File.read(File.join(@work, "load.graph")))
        mine = places.select do |place|
          loaded.include?(place.file) && !resolved.fetch(place.file, []).include?(place.line)
        end
        @own = mine.reject(&:autoload)
        mine.select(&:autoload).map { |place| [place.file, place.line] }
      end

      # The lines about the reads of the place of a file in the compiled
      # part, for a binary that has such a part.
      def machine_note
        return if @own.nil? || @own.empty?
        first = @own.first
        say "#{first.file.delete_prefix(@root + '/')}:#{first.line}: #{first.what}"
        count = @own.size == 1 ? "1 place" : "#{@own.size} places"
        say "the compiled part reads such a path as a path of this machine (#{count} of the gems)"
      end

      # spinel alone. nil when it made the binary, else the places that
      # it refuses (Select::Refusals). Any other failure (a syntax error,
      # a failure of the C compiler) is the failure of the command, with
      # the output of spinel. With show false, the lines of a compile
      # that works stay out: they name a binary that is not the result.
      def native(file, out, show: true)
        said = alone(file, out)
        if said.ok?
          said.lines.each { |l| $stderr.puts l } if show
          return nil
        end
        if said.failure?
          said.lines.each { |l| $stderr.puts l }
          raise Failure, "spinel failed on #{file}"
        end
        said
      end

      # --select: spinel alone once more, with the Integer of the
      # interpreter (--int-overflow of the kit). The native part of a
      # binary with the interpreter has that Integer, and spinel refuses
      # with it another set of places. A program that spinel compiles so
      # has no place for the interpreter. It answers true when spinel made
      # the binary. A kit with the Integer of spinel has no second run.
      def as_interpreter(file, out, show:)
        return false if @kit.overflow == SPINEL_OVERFLOW
        said = alone(file, out, OVERFLOW, @kit.overflow)
        return false unless said.ok?
        said.lines.each { |l| $stderr.puts l } if show
        true
      end

      # One run of spinel on the program, for a binary of spinel alone.
      # With --dry-run, spinel writes the C source only: it refuses the
      # same places, and the C compiler does not run.
      def alone(file, out, *options)
        text = File.join(@work, "spinel.out")
        line = [@kit.spinel, *(@dry ? [C_ONLY] : []), *options, *bundler_stub, *@gems.options, file, "-o", out].shelljoin
        ok = system("cd #{@root.shellescape} && #{line} > #{text.shellescape} 2>&1")
        said = Select::Refusals.new(ok, File.readlines(text, chomp: true))
        # a place that spinel compiles to a raise: the binary of spinel
        # alone with the raise is not the result
        File.delete(out) if said.raised? && File.file?(out)
        said
      end

      # The places that spinel refuses go to the user, as the reason for
      # the interpreter.
      def notice(said)
        said.list.each { |refusal| say "#{refusal.place}: #{refusal.why}" }
        say "spinel does not compile #{said.list.size == 1 ? 'that place' : 'those places'}, " \
            "so the interpreter goes in the binary"
      end

      # libs: the libraries of IRB for the binary (IrbLibs), or nil. Their
      # files follow the files of the program, after --file of the tool.
      def with_interpreter(file, out, libs)
        File.write(@log, "")
        program = program_of(file)
        tool("embed_gen.rb", *program.table, *libs&.pairs, *@gems.pairs, to: "embed.inc")
        fresh(out) { |path| link(program, file, path, libs) }
      end

      # the files of the program, from its load graph
      def program_of(file)
        graph = File.join(@work, "load.graph")
        sh([@kit.spinel, file, "--dump-load-graph", *@gems.options].shelljoin + " > #{graph.shellescape}")
        Program.new(@kit, File.realpath(at(file)), File.read(graph), gems: @gems.dirs)
      end

      # The flag of the C compiler for the lib directories of the gems:
      # their paths in the binary are in its $LOAD_PATH, so a require of
      # a gem finds its file in the table.
      def gem_path
        return [] unless @gems.any?
        ["-DFX_XPIN_LOAD_PATH=#{@gems.load_path.join(File::PATH_SEPARATOR).inspect}".shellescape]
      end

      # --select: the choice of the places that the interpreter runs
      # (select.rb), and the binary of a program that has one. It answers
      # the choice. rewritten: the directory of --rewritten, or nil. dry:
      # --dry-run, which stops after the choice.
      #
      # The binary is the interpreter with the program as its native part.
      # Its table has the files of the program as the user wrote them: the
      # interpreter reads the source of a native file for the methods that
      # it runs itself (src/walk.c, the fill of the kernel), and it takes
      # a require of such a file as done.
      def selected(file, out, rewritten, dry, autoloads)
        File.write(@log, "")
        main = File.realpath(at(file))
        # spinel reads the program at the same path in another directory
        unless !file.start_with?("/") && !file.split("/").include?("..") && File.expand_path(file, @root) == main
          return Select.none("#{file} is not a path from this directory with no link")
        end
        program = program_of(file)
        dir = rewritten ? at(rewritten) : File.join(@work, "stage")
        begin
          Dir.mkdir(dir)
        rescue SystemCallError => e
          raise Failure, "cannot make the directory #{rewritten}: #{e.message.sub(/ @ .*\z/m, '')}"
        end
        # the choice has the files under the directory of the user, and
        # the files of the gems of RubyGems
        stage = Select::Stage.new(dir, @root, main, (program.files + program.gem_files).uniq.sort,
                                  File.read(File.join(@work, "load.graph")), gems: @gems.dirs)
        return Select.none("#{stage.outside} is not under this directory") if stage.outside
        if stage.taken
          return Select.none("#{stage.taken} is at a path that the build gives the gems (#{Select::Stage::GEMS})")
        end
        stage.build
        kernel_c = File.join(@work, "kernel.c")
        # an autoload of a path of the run can load each file of the gems
        # that spinel does not compile
        others = autoloads.empty? ? [] : @gems.ruby_files - program.gem_files
        # with no list of the user, the choice tries a smaller table at a
        # refusal with no rule, to tell the user of it (select/table.rb)
        selection = Select.run(stage, autoloads, others, try: @classes.nil?) do |at, classes|
          trial(at, file, kernel_c, stage.options, classes || @classes)
        end
        return selection unless selection.native?
        # the places go to the user before the link, which takes the time
        selection.parts.each do |part|
          note = part.note ? " (#{part.note})" : ""
          say "#{part.file.delete_prefix(@root + '/')}:#{part.line}: the interpreter runs the #{part.what}#{note}"
        end
        return selection if dry
        kernel = File.read(kernel_c)
        File.write(File.join(@work, "kernel_defines.h"), NativePart.defines(kernel))
        tool("entry_gen.rb", "", File.join(@work, "kernel.h"), to: "entries.c")
        tool("ivar_gen.rb", kernel_c, to: "ivars.c")
        native = NativePart.names(kernel).filter_map { |name| stage.original(name) }.uniq.sort
        paths = native.map { |f| @gems.path(f) || program.path(f) }
        File.write(File.join(@work, "sources.c"), NativePart.sources_text(paths, @gems.load_path))
        tool("embed_gen.rb", *program.table, *@gems.pairs, to: "embed.inc")
        fresh(out) { |path| link(program, file, path, nil, kernel) }
        selection
      end

      # One run of spinel on the program in a directory of the choice: the
      # C file of a library. Its output goes in the log. classes: the
      # classes of the table of the methods that the interpreter calls,
      # or nil for all classes.
      def trial(dir, file, kernel_c, gems, classes = nil)
        text = File.join(@work, "spinel.out")
        table = classes ? classes.join(",") : NativePart::ALL
        line = [@kit.spinel, file, "-c", "-o", kernel_c, *NativePart.options(@kit, table), *bundler_stub, *gems].shelljoin
        ok = system("cd #{dir.shellescape} && #{line} > #{text.shellescape} 2>&1")
        File.write(@log, "$ #{line}\n#{File.read(text)}", mode: "a")
        Select::Refusals.new(ok, File.readlines(text, chomp: true))
      end

      # The -I directory with a bundler/setup.rb stub for compiled code.
      # The build puts the chosen gems in the binary, so bundler/setup
      # defines the Bundler module and skips the Gemfile and lockfile.
      def bundler_stub
        dir = File.join(@work, "bundler_stub")
        file = File.join(dir, "bundler", "setup.rb")
        unless File.file?(file)
          FileUtils.mkdir_p(File.dirname(file))
          File.write(file, <<~RUBY)
            module Bundler
              class BundlerError < StandardError; end
              class GemfileNotFound < BundlerError; end
              class LockfileError < BundlerError; end

              class << self
                private

                def method_missing(name, *args)
                  raise NoMethodError.new("undefined method '\#{name}' for module Bundler: Fluxpinel does not have Bundler.\#{name}",
                                          name, args, receiver: self)
                end
              end
            end
          RUBY
        end
        ["-I", dir]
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
      # it. libs: the libraries of IRB in the table, or nil. kernel: the
      # text of the C file of a program that is the native part of the
      # binary (native_part.rb), or nil.
      def link(program, name, binary, libs, kernel = nil)
        env = { "CPATH" => @kit.cpath, "LIBRARY_PATH" => @kit.library_path }.reject { |_, v| v.empty? }
        work = @work.shellescape
        native = kernel ? ["-include #{work}/sources.c", *NativePart.cc(@kit, @work, program: true)] : []
        line = [
          *env.map { |key, value| "#{key}=#{value.shellescape}" },
          @kit.cc, "-I#{work}", @kit.cflags, *program.defines(name, native: !kernel.nil?), *libs&.define, *native,
          *(kernel ? [] : gem_path),
          @kit.flags_of(@kit.off_flags), "-o #{binary.shellescape}", "#{@kit.src.shellescape}/main.c",
          @kit.flags_of(@kit.native_flags), @kit.libs, kernel ? NativePart.links(kernel) : ""
        ]
        sh(line.reject(&:empty?).join(" "))
      end

      def now
        Process.clock_gettime(Process::CLOCK_MONOTONIC)
      end

      # A line of the command: on stderr, and on stdout for --dry-run,
      # where the lines are the result.
      def say(text)
        @to.puts "#{@prog}: #{text}"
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
