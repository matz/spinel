# build.rb -- xpin build: the binary of the interpreter with the native
# part of the project.
#
# The steps are those of the host build of the Makefile of Fluxpinel
# (docs/design.md, section 3.6), with the files of the build kit:
#
#   1. spin finds the packages of the project and compiles their C code
#      (`spin flags`, flags.rb)
#   2. spinel compiles the file of `native_root` to C, as a library
#      (kernel.c)
#   3. the tools of the kit write the wrappers of the entries and the boxes
#      of the ivars (entries.c, ivars.c)
#   4. the C compiler makes one binary from Fluxpinel, the three files and
#      the C code of the packages
#
# A project with no `native_root` has no steps 2 and 3: its binary is Fluxpinel
# with the C code of the packages.
#
# `xpin build --executables` makes an executable for each bin/NAME.rb of
# the project too, as `spin build` does for a project of spinel alone.
# An executable is the binary of the project with a program inside
# (program.rb):
#
#   5. spinel names each file that bin/NAME.rb requires
#   6. tools/embed_gen.rb of the kit writes the table of the files: those
#      of the program, those of the native part and the Ruby files of the
#      libraries
#   7. the C compiler makes the executable as in step 4, with the table
#
# An executable takes no option and no FILE.rb: each argument goes to
# ARGV. It reads no file of the project and no file of the kit when it
# runs. Its interpreter runs bin/NAME.rb and each file of the program
# that is not in the native part.
#
# The output is in build/xpin of the project:
#
#   build/xpin/fluxpinel    the binary
#   build/xpin/bin/NAME     the executable of bin/NAME.rb (--executables)
#   build/xpin/build.log    the output of the commands of the last build
#   build/xpin/built        what the binary came from: the stamp of the kit,
#                           the settings, the line of `spin flags` and
#                           each source file
#   build/xpin/work/        the files of the steps

require "fileutils"
require "rbconfig"
require "shellwords"

module Fluxpinel
  module Xpin
    class Build
      OUT = "build/xpin"
      # the directory of the programs of a project, and of the executables
      # in OUT
      BIN = "bin"
      ALLOW = "--allow-native-build"
      EXECUTABLES = "--executables"
      FLAGS = "spin.flags"
      # `xpin run` starts a build with it; it is not for the user
      BACKGROUND = "--background"

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = root
        @out = File.join(root, OUT)
        @work = File.join(@out, "work")
        @log = File.join(@out, "build.log")
      end

      def run(args)
        others = args - [ALLOW, EXECUTABLES, BACKGROUND]
        raise Failure, "build takes #{ALLOW} and #{EXECUTABLES}, and no other argument" unless others.empty?
        settings = Settings.read(File.join(@root, "spin.toml"))
        native = settings.native_root
        source = native && File.expand_path(native, @root)
        if native && !File.file?(source)
          raise Failure, "#{settings.path}: native_root names #{native}, which is not a file"
        end
        programs = args.include?(EXECUTABLES) ? programs_of(settings) : []

        # a build in the background leaves the terminal of `xpin run`, so
        # an interrupt of the program does not stop it
        if args.include?(BACKGROUND)
          begin
            Process.setsid
          rescue SystemCallError
            nil
          end
        end
        last = Record.read(@root)
        say "the last build took #{seconds(last.seconds)}" if last && last.seconds > 0
        started = Time.now.to_f
        @state = State.new(@root)
        unless @state.claim(started)
          raise Failure, "a build of the project runs now (#{@prog} status shows it)"
        end
        ok = false
        begin
          make(settings, source, args.include?(ALLOW), started, programs)
          ok = true
        ensure
          @state.release(ok)
          @state = nil
        end
      end

      # The flags of the project (flags.rb), from `spin flags`. It starts
      # the log of a build. `xpin run` calls it with no message, for a run
      # that can go on with no build.
      def packages(allow, quiet: false)
        FileUtils.mkdir_p(@work)
        File.write(@log, "")
        step("spin reads the packages", quiet: quiet) { spin_flags(allow) }
        Flags.new(File.read(File.join(@work, FLAGS)), threads?)
      end

      # The flags of the last call of `spin flags`, or nil when spin.toml
      # or spin.lock is newer than them.
      def packages_of_last
        file = File.join(@work, FLAGS)
        return nil unless File.file?(file)
        at = File.mtime(file)
        inputs = %w[spin.toml spin.lock].map { |f| File.join(@root, f) }.select { |f| File.file?(f) }
        return nil if inputs.any? { |f| File.mtime(f) > at }
        Flags.new(File.read(file), threads?)
      end

      private

      # The programs of the project for --executables: each bin/NAME.rb,
      # as a path from the project. A project with `main` has no such
      # program: its binary starts in native code and takes no script.
      def programs_of(settings)
        if settings.main
          raise Failure, "#{settings.path}: main makes the binary the program, so the project has no #{EXECUTABLES}"
        end
        found = Dir.children(File.join(@root, BIN)).select { |f| f.end_with?(".rb") }.sort if File.directory?(File.join(@root, BIN))
        raise Failure, "#{EXECUTABLES} needs a program: the project has no #{BIN}/NAME.rb" if found.nil? || found.empty?
        found.map { |f| "#{BIN}/#{f}" }
      end

      def make(settings, source, allow, started, programs)
        native = settings.native_root
        start = now
        flags = packages(allow)
        if native.nil? && flags.links.empty?
          raise Failure, "#{settings.path}: [fluxpinel] has no native_root and no package has C code, " \
                         "so the project has no native part"
        end
        sources = []
        kernel = nil
        if native
          kernel_c = File.join(@work, "kernel.c")
          step("spinel compiles #{native}") { spinel(source, kernel_c, settings.main, flags) }
          kernel = File.read(kernel_c)
          File.write(File.join(@work, "kernel_defines.h"), defines_of(kernel))
          sources = sources_of(kernel)
        end
        File.write(File.join(@work, "sources.c"), sources_c(sources, flags))
        step("the C compiler makes the binary") do
          if kernel
            tool("entry_gen.rb", settings.main.to_s, File.join(@work, "kernel.h"), to: "entries.c")
            tool("ivar_gen.rb", kernel_c, to: "ivars.c")
          end
          link(kernel, settings.main, [flags.links.shelljoin, kernel ? links_of(kernel) : ""].reject(&:empty?).join(" "))
          # the binary tells the methods of its kernel that its
          # interpreter runs (fills.rb), and runs no program
          fills = File.join(@work, Fills::FILE)
          sh("FLUXPINEL_FILLS=1 #{File.join(@work, 'fluxpinel').shellescape} < /dev/null > #{fills.shellescape}")
        end
        made = programs.map do |file|
          name = File.basename(file, ".rb")
          step("the C compiler makes #{OUT}/#{BIN}/#{name}, with #{file} inside") do
            executable(file, name, kernel, sources, flags)
          end
          name
        end
        # Each output goes to its place after the last step, so a build
        # that fails leaves the outputs of the build before it.
        File.rename(File.join(@work, "fluxpinel"), File.join(@out, "fluxpinel"))
        File.rename(File.join(@work, Fills::FILE), File.join(@out, Fills::FILE))
        unless made.empty?
          bin = File.join(@out, BIN)
          FileUtils.mkdir_p(bin)
          made.each { |name| File.rename(staged(name), File.join(bin, name)) }
          # an executable of an earlier build whose program is not there now
          (Dir.children(bin) - made).each { |name| File.delete(File.join(bin, name)) }
        end
        fills = Fills.read(@root)
        say "#{fills.summary} (#{@prog} check lists them)" unless fills.empty?
        took = now - start
        File.write(File.join(@out, "built"),
                   Record.text(stamp: @kit.stamp, native_root: settings.native_root, main: settings.main,
                               flags: flags.text, started: started, seconds: format("%.1f", took),
                               sources: [File.realpath(settings.path), *sources]))
        say "built #{["#{OUT}/fluxpinel", *made.map { |name| "#{OUT}/#{BIN}/#{name}" }].join(', ')} in #{seconds(took)}"
      end

      # the executable NAME in the work directory, before it goes to its
      # place
      def staged(name)
        File.join(@work, "program", name, "binary")
      end

      # The executable of a program (bin/NAME.rb): the binary of the
      # project with the files of the program inside. The table has the
      # files that the main file requires and the files of the native
      # part: the interpreter of the executable reads the source of a
      # native file for the methods that it runs itself (fills.rb), and it
      # takes a require of such a file as done. The paths of the list of
      # native files are thus those of the table.
      def executable(file, name, kernel, sources, flags)
        to = File.join("program", name)
        work = File.join(@work, to)
        FileUtils.mkdir_p(work)
        graph = File.join(work, "load.graph")
        sh([@kit.spinel, file, "--dump-load-graph"].shelljoin + " #{flags.text} > #{graph.shellescape}")
        main = File.realpath(File.expand_path(file, @root))
        dirs = flags.dirs.select { |d| File.directory?(d) }.map { |d| File.realpath(d) }
        program = Program.new(@kit, main, File.read(graph), inside(sources, flags), dirs)
        tool("embed_gen.rb", *program.table, to: File.join(to, "embed.inc"))
        native = inside(sources, flags).map { |f| program.path(f) }
        File.write(File.join(work, "sources.c"), sources_text(native, dirs.filter_map { |d| program.path(d) }))
        link(kernel, nil, [flags.links.shelljoin, kernel ? links_of(kernel) : ""].reject(&:empty?).join(" "),
             out: staged(name), dir: work, defines: program.defines(file))
      end

      def now
        Process.clock_gettime(Process::CLOCK_MONOTONIC)
      end

      def seconds(t)
        format("%.1f s", t)
      end

      def say(text)
        $stderr.puts "#{@prog}: #{text}"
      end

      def step(what, quiet: false)
        say what unless quiet
        @state&.step(what)
        start = now
        yield
        File.write(@log, "# #{what}: #{seconds(now - start)}\n", mode: "a")
      end

      # Runs a line of the shell in the project, with its output in the log.
      # A failure shows the end of the log.
      def sh(line)
        File.write(@log, "$ #{line}\n", mode: "a")
        return if system("cd #{@root.shellescape} && { #{line}; } >> #{@log.shellescape} 2>&1")
        tail = File.readlines(@log).last(30).join
        raise Failure, "the build failed. The end of #{OUT}/build.log:\n#{tail}"
      end

      # The flags of the project, in work/spin.flags: `spin flags` finds the
      # packages of [dependencies] and compiles their C code. A package
      # with a build step of its own needs the consent of the user (ALLOW);
      # spin has no terminal here, so it asks no question.
      def spin_flags(allow)
        out = File.join(@work, FLAGS)
        sh([@kit.spin, "flags", *(allow ? [ALLOW] : [])].shelljoin + " > #{out.shellescape} < /dev/null")
      end

      # the build of Fluxpinel has threads: a package has an object for it
      def threads?
        @kit.cflags.split.include?("-DSP_THREADS")
      end

      def spinel(source, kernel_c, main, flags)
        args = [@kit.spinel, source, "-c", "-o", kernel_c, "--force", "--int-overflow", @kit.overflow,
                "-I", @kit.kernel, "--ext-init", "fx_kernel_init", "--ext-class", "all"]
        args.push("--ext-entry", main) if main
        sh(args.shelljoin + " " + flags.text)
      end

      # a tool of the kit, which this interpreter runs
      def tool(name, *args, to:)
        sh([RbConfig.ruby, File.join(@kit.tools, name), *args].shelljoin + " > " + File.join(@work, to).shellescape)
      end

      # The binary: Fluxpinel with the kernel, or Fluxpinel alone for a
      # project with no native part of its own (kernel is nil). links are
      # the inputs of the link that the packages and the kernel add. dir
      # has sources.c, and the table of an executable, whose flags are
      # defines.
      def link(kernel, main, links, out: File.join(@work, "fluxpinel"), dir: @work, defines: [])
        env = { "CPATH" => @kit.cpath, "LIBRARY_PATH" => @kit.library_path }.reject { |_, v| v.empty? }
        work = @work.shellescape
        dir = dir.shellescape
        src = @kit.src.shellescape
        with_kernel = [
          "-DFX_KERNEL=fx_kernel_init", *(main ? ["'-DFX_KERNEL_MAIN=\"#{main}\"'"] : []),
          "-include #{src}/kernel_prelude.h", "-include #{work}/kernel.c",
          "-include #{work}/entries.c", "-include #{work}/ivars.c"
        ]
        line = [
          *env.map { |name, value| "#{name}=#{value.shellescape}" },
          @kit.cc, @kit.cflags, *defines, *["-I#{dir}", "-I#{work}"].uniq, "-include #{dir}/sources.c",
          *(kernel ? with_kernel : []),
          @kit.flags_of(@kit.off_flags), "-o #{out.shellescape}", "#{src}/main.c",
          @kit.flags_of(@kit.native_flags), @kit.libs, links
        ]
        sh(line.reject(&:empty?).join(" "))
      end

      # the defines of the kernel before its include of spinel_rt.h, for
      # kernel_prelude.h of the kit
      def defines_of(kernel)
        head = kernel.lines.take_while { |l| !l.start_with?('#include "spinel_rt.h"') }
        head.grep(/\A#define/).join
      end

      # the libraries that the kernel binds (ffi_lib): spinel names each one
      # in a comment of the kernel C
      def links_of(kernel)
        kernel.scan(%r{^/\* SPINEL_LINK: (.*) \*/$}).flatten.uniq.sort.join(" ")
      end

      # The source files of the kernel, as real paths: the #line directives
      # name them.
      def sources_of(kernel)
        Build.sources_of(kernel, @root)
      end

      def self.sources_of(kernel, root)
        files = kernel.scan(/^#line \d+ "([^"<]*)"/).flatten.uniq
        files.map { |f| File.expand_path(f, root) }.select { |f| File.file?(f) }.map { |f| File.realpath(f) }.uniq.sort
      end

      # The files of the project and of its packages in the kernel, for the
      # require of the interpreter (src/load.c, FX_KERNEL_SOURCES), and the
      # directories of the packages for $LOAD_PATH (src/main.c,
      # FX_XPIN_LOAD_PATH). A file outside them (a library of spinel) is
      # not in the list: the interpreter has its own copy of such a library.
      def sources_c(sources, flags)
        sources_text(inside(sources, flags), flags.dirs)
      end

      # the files of the kernel that are files of the project or of one of
      # its packages
      def inside(sources, flags)
        dirs = [@root, *flags.dirs].select { |d| File.directory?(d) }.map { |d| File.realpath(d) + "/" }
        sources.select { |f| dirs.any? { |d| f.start_with?(d) } }
      end

      # sources.c: the list of the native files, and the directories of
      # the packages
      def sources_text(files, dirs)
        rows = files.map { |f| "  #{f.inspect},\n" }
        path = dirs.empty? ? "" : "#define FX_XPIN_LOAD_PATH #{dirs.join(':').inspect}\n"
        "#define FX_KERNEL_SOURCES 1\n#{path}static const char *const fx_kernel_sources[] = {\n#{rows.join}  0\n};\n"
      end
    end
  end
end
