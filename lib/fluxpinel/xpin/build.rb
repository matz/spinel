# build.rb -- xpin build: the binary of the interpreter with the native
# part of the project.
#
# The steps are those of the host build of the Makefile of Fluxpinel
# (docs/design.md, section 3.6), with the files of the build kit:
#
#   1. spinel compiles the file of `aot` to C, as a library (kernel.c)
#   2. the tools of the kit write the wrappers of the entries and the boxes
#      of the ivars (entries.c, ivars.c)
#   3. the C compiler makes one binary from Fluxpinel and the three files
#
# The output is in build/xpin of the project:
#
#   build/xpin/fluxpinel    the binary
#   build/xpin/build.log    the output of the commands of the last build
#   build/xpin/built        what the binary came from: the stamp of the kit,
#                           the settings and each source file
#   build/xpin/work/        the files of the steps

require "fileutils"
require "rbconfig"
require "shellwords"

module Fluxpinel
  module Xpin
    class Build
      OUT = "build/xpin"

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = root
        @out = File.join(root, OUT)
        @work = File.join(@out, "work")
        @log = File.join(@out, "build.log")
      end

      def run(args)
        raise Failure, "build takes no argument" unless args.empty?
        settings = Settings.read(File.join(@root, "spin.toml"))
        aot = settings.aot or raise Failure, "#{settings.path}: [fluxpinel] has no aot, so the project has no native part"
        source = File.expand_path(aot, @root)
        raise Failure, "#{settings.path}: aot names #{aot}, which is not a file" unless File.file?(source)

        FileUtils.mkdir_p(@work)
        File.write(@log, "")
        start = now
        kernel_c = File.join(@work, "kernel.c")
        step("spinel compiles #{aot}") { spinel(source, kernel_c, settings.main) }
        kernel = File.read(kernel_c)
        File.write(File.join(@work, "kernel_defines.h"), defines_of(kernel))
        sources = sources_of(kernel)
        File.write(File.join(@work, "sources.c"), sources_c(sources))
        step("the C compiler makes the binary") do
          tool("entry_gen.rb", settings.main.to_s, File.join(@work, "kernel.h"), to: "entries.c")
          tool("ivar_gen.rb", kernel_c, to: "ivars.c")
          link(settings.main, links_of(kernel))
        end
        binary = File.join(@out, "fluxpinel")
        File.rename(File.join(@work, "fluxpinel"), binary)
        File.write(File.join(@out, "built"), record(settings, sources))
        say "built #{OUT}/fluxpinel in #{seconds(now - start)}"
      end

      private

      def now
        Process.clock_gettime(Process::CLOCK_MONOTONIC)
      end

      def seconds(t)
        format("%.1f s", t)
      end

      def say(text)
        $stderr.puts "#{@prog}: #{text}"
      end

      def step(what)
        say what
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

      def spinel(source, kernel_c, main)
        args = [@kit.spinel, source, "-c", "-o", kernel_c, "--force", "--int-overflow", @kit.overflow,
                "-I", @kit.kernel, "--ext-init", "fx_kernel_init", "--ext-class", "all"]
        args.push("--ext-entry", main) if main
        sh(args.shelljoin)
      end

      # a tool of the kit, which this interpreter runs
      def tool(name, *args, to:)
        sh([RbConfig.ruby, File.join(@kit.tools, name), *args].shelljoin + " > " + File.join(@work, to).shellescape)
      end

      def link(main, kernel_links)
        env = { "CPATH" => @kit.cpath, "LIBRARY_PATH" => @kit.library_path }.reject { |_, v| v.empty? }
        work = @work.shellescape
        src = @kit.src.shellescape
        line = [
          *env.map { |name, value| "#{name}=#{value.shellescape}" },
          @kit.cc, @kit.cflags, "-I#{work}", "-DFX_KERNEL=fx_kernel_init",
          *(main ? ["'-DFX_KERNEL_MAIN=\"#{main}\"'"] : []),
          "-include #{work}/sources.c", "-include #{src}/kernel_prelude.h", "-include #{work}/kernel.c",
          "-include #{work}/entries.c", "-include #{work}/ivars.c",
          @kit.flags_of(@kit.off_flags), "-o #{work}/fluxpinel", "#{src}/main.c",
          @kit.flags_of(@kit.native_flags), @kit.libs, kernel_links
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
        files = kernel.scan(/^#line \d+ "([^"<]*)"/).flatten.uniq
        files.map { |f| File.expand_path(f, @root) }.select { |f| File.file?(f) }.map { |f| File.realpath(f) }.uniq.sort
      end

      # The files of the project in the kernel, for the require of the
      # interpreter (src/load.c, FX_KERNEL_SOURCES). A file outside the
      # project (a library of spinel) is not in the list: the interpreter
      # has its own copy of such a library.
      def sources_c(sources)
        inside = File.realpath(@root) + "/"
        rows = sources.select { |f| f.start_with?(inside) }.map { |f| "  #{f.inspect},\n" }
        "#define FX_KERNEL_SOURCES 1\nstatic const char *const fx_kernel_sources[] = {\n#{rows.join}  0\n};\n"
      end

      def record(settings, sources)
        ["stamp=#{@kit.stamp}", "aot=#{settings.aot}", "main=#{settings.main}",
         "source=#{settings.path}", *sources.map { |f| "source=#{f}" }].join("\n") + "\n"
      end
    end
  end
end
