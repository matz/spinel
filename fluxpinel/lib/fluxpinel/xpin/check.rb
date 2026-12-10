# check.rb -- xpin check: the step of the project and what stops the next
# one.
#
#   xpin check [--types] [FILE...]
#
# It makes no binary. spinel writes the C of the native part only, with
# each place that it refuses (--defer-refusals) and each parameter or
# return that takes the slow path (--warn-widen). That takes less than a
# second.
#
# With FILE, spinel compiles each FILE alone in place of the file of
# `native_root`: the check of a file before it goes into the native part.
#
# The output is on stdout. The status is 1 when spinel refuses a place.
# The files of the check are in build/xpin/check, away from those of a
# build.

require "fileutils"
require "shellwords"

module Fluxpinel
  module Xpin
    class Check
      OUT = "build/xpin/check"
      TYPES = "--types"

      # what spinel tells about one source file
      Report = Struct.new(:ok, :files, :refusals, :untyped, :integers, :output)

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = File.realpath(root)
        @out = File.join(@root, OUT)
      end

      def run(args)
        @types = args.include?(TYPES)
        files = args - [TYPES]
        option = files.find { |f| f.start_with?("-") }
        raise Failure, "check has no option #{option} (#{@prog} check [#{TYPES}] [FILE...])" if option
        missing = files.find { |f| !File.file?(File.expand_path(f, @root)) }
        raise Failure, "#{missing} is not a file" if missing
        @settings = Settings.read(File.join(@root, "spin.toml"))
        native = @settings.native_root
        if native && !File.file?(File.expand_path(native, @root))
          raise Failure, "#{@settings.path}: native_root names #{native}, which is not a file"
        end
        FileUtils.mkdir_p(@out)
        @flags = flags
        files.empty? ? project : each_file(files)
      end

      private

      # The flags of spin for the project. A build that runs now owns the
      # files of `spin flags`, so the check takes the last ones then.
      def flags
        return Flags.new("", false) unless @settings.dependencies?
        build = Build.new(@prog, @kit, @root)
        last = build.packages_of_last
        return last if last
        return Flags.new("", false) if State.new(@root).running
        build.packages(false, quiet: true)
      end

      def project
        native = @settings.native_root
        with_c = !@flags.links.empty?
        if native.nil?
          if @settings.dependencies?
            puts "step 1: the project has packages, and no native part of its own"
            puts "a package has C code: #{@prog} build makes the interpreter with that code" if with_c
          else
            puts "step 0: the project has no setting, and the interpreter runs the program"
          end
          puts "next: native_root = \"FILE\" in [fluxpinel] of spin.toml makes FILE the native part (step 2)"
          puts "      #{@prog} check FILE tells whether spinel compiles FILE"
          return 0
        end
        main = @settings.main
        if main
          puts "step 4: a native program, which starts at #{main} (native_root = #{native.inspect})"
        else
          puts "step 2: a native part (native_root = #{native.inspect})"
        end
        report = spinel(native, main)
        show(report, "the native part")
        fills
        if !report.ok
          puts "next: repair the first line above"
        elsif !report.refusals.empty?
          puts "next: repair each place above, or take its file out of the native part"
        elsif !report.untyped.empty?
          puts "next (step 3): a type for a parameter or a return makes its code fast, " \
               "as the comment `#: (Integer) -> Integer` before a method does"
        else
          puts "next: nothing stops the native part"
          puts "      main = \"App.main\" in [fluxpinel] makes a native program (step 4)" unless main
        end
        report.ok && report.refusals.empty? ? 0 : 1
      end

      # The methods of the native part that the interpreter runs
      # (fills.rb). The binary of the last build tells them, so the list
      # is that of the last build.
      def fills
        record = Record.read(@root)
        if record.nil?
          puts "#{@prog} build tells the methods of the native part that the interpreter runs"
          return
        end
        list = Fills.read(@root)
        old = record.stale(@kit, @settings, @root) ? ", in the last build, which is old" : ""
        if list.empty?
          puts "the interpreter runs no method of the native part#{old}"
        else
          puts "#{list.summary}#{old}:"
          list.lines.each { |line| puts "  #{line}" }
        end
      end

      def each_file(files)
        status = 0
        files.each do |file|
          report = spinel(file, nil)
          show(report, file)
          status = 1 unless report.ok && report.refusals.empty?
        end
        status
      end

      def show(report, what)
        unless report.ok
          puts "spinel does not read #{what}:"
          report.output.each { |line| puts "  #{line}" }
          return
        end
        puts "#{what} has #{count(report.files.size, 'file')}:"
        report.files.each { |f| puts "  #{f}" }
        if report.refusals.empty?
          puts "spinel compiles each line of #{what}"
        else
          puts "spinel cannot compile #{count(report.refusals.size, 'place')}:"
          report.refusals.each { |line| puts "  #{line}" }
        end
        slots(report.untyped, "with no type (the slow path)")
        slots(report.integers, "of Integer, which is a boxed value in a binary of #{@prog} build")
      end

      # the count of the parameters and returns of one kind, or each one
      # with --types
      def slots(lines, kind)
        return if lines.empty?
        n = count(lines.size, "parameter or return", "parameters or returns")
        if @types
          puts "#{n} #{kind}:"
          lines.each { |line| puts "  #{line}" }
        else
          puts "#{n} #{kind}; #{@prog} check #{TYPES} lists them"
        end
      end

      def count(n, one, many = one + "s")
        "#{n} #{n == 1 ? one : many}"
      end

      # What spinel tells about one source file of the project, as
      # `xpin build` compiles it. A binary of `xpin build` is in promote
      # mode, where each Integer of a parameter or a return is a boxed
      # value, with a type or with none. One more run in raise mode gives
      # the places that have no type; the other places of the first run
      # are the Integers.
      def spinel(source, main)
        ok, output, kernel = compile(source, main, @kit.overflow)
        return Report.new(false, [], [], [], [], output) unless ok
        files = Build.sources_of(kernel, @root).select { |f| mine?(f) }.map { |f| f.delete_prefix(@root + "/") }
        slow = untyped_of(output)
        untyped = slow
        if @kit.overflow != "raise"
          ok, raise_output, = compile(source, main, "raise")
          untyped = untyped_of(raise_output) if ok
        end
        Report.new(true, files, refusals_of(output), untyped, slow - untyped, output)
      end

      # one run of spinel with no C compiler: whether it wrote the C, its
      # lines of output, and the C
      def compile(source, main, overflow)
        kernel_c = File.join(@out, "kernel.c")
        text = File.join(@out, "spinel.out")
        File.delete(kernel_c) if File.exist?(kernel_c)
        args = [@kit.spinel, source, "-c", "-o", kernel_c, "--force", "--int-overflow", overflow,
                "-I", @kit.kernel, "--ext-init", "fx_kernel_init", "--ext-class", "all",
                "--defer-refusals", "--warn-widen"]
        args.push("--ext-entry", main) if main
        line = "#{args.shelljoin} #{@flags.text}"
        ok = system("cd #{@root.shellescape} && { #{line}; } > #{text.shellescape} 2>&1")
        output = File.readlines(text, chomp: true).map { |l| l.delete_prefix("spinel: ").gsub(@root + "/", "") }
        ok &&= File.file?(kernel_c)
        [ok, output, ok ? File.read(kernel_c) : ""]
      end

      # `FILE:LINE: text: node N (...)`: a place that spinel refuses. The
      # text after `: node` is for the developers of spinel.
      def refusals_of(output)
        output.grep(/\A[^:]+:\d+: /).map { |l| l.sub(/: node \d+ \(.*\z/, "").sub(/\A([^:]+:\d+: )unsupported /, '\1') }
      end

      # `FILE:LINE:COLUMN: warning: ... widened to untyped ...`, as
      # `FILE:LINE:COLUMN: ...`. A method with spinel_ext_ in its name is
      # one that spinel makes for the table of --ext-class.
      def untyped_of(output)
        output.grep(/\A[^:]+:\d+:\d+: warning: .* widened to untyped/)
              .select { |l| !l.include?("spinel_ext_") && mine?(l[/\A[^:]+/]) }
              .map { |l| l.sub("warning: ", "").sub(/ widened to untyped.*\z/, "") }
      end

      # Whether the file is of the project or of one of its packages. A
      # library of spinel or a file of the kit is in the kernel too, and
      # the user does not change it.
      def mine?(file)
        return true unless file.start_with?("/")
        @mine ||= [@root, *@flags.dirs].select { |d| File.directory?(d) }.map { |d| File.realpath(d) + "/" }
        @mine.any? { |d| file.start_with?(d) }
      end
    end
  end
end
