# run.rb -- xpin run: the program of the project, the fastest way that is
# ready.
#
#   xpin run [NAME] [-- ARG...]
#
# The program is bin/NAME.rb, as in `spin run`. NAME can be absent when
# bin has one program. A project with `main` in [fluxpinel] has no NAME:
# its program starts at that method.
#
# - The binary of `xpin build` is up to date (record.rb): it runs the
#   program.
# - The binary is old or absent: `on_stale` of [fluxpinel] decides.
#   "interpret" runs the program in the interpreter at once. "build"
#   builds first. "ask" asks on a terminal, and is "interpret" elsewhere.
# - A package has C code: the interpreter alone does not have that code,
#   so the build runs first, for each value of `on_stale`.
# - The project has no `aot` and no such package: the interpreter runs the
#   program, and there is nothing to build.
#
# One line on stderr tells what an old binary caused. `notice = "off"`
# of [fluxpinel] stops the line.

require "rbconfig"

module Fluxpinel
  module Xpin
    class Run
      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = File.realpath(root)
      end

      def run(args)
        cut = args.index("--")
        names = cut ? args[0...cut] : args
        rest = cut ? args[(cut + 1)..] : []
        @settings = Settings.read(File.join(@root, "spin.toml"))
        script = program(names)
        record = Record.read(@root)
        reason = record ? record.stale(@kit, @settings, @root) : "the project has no build yet"
        binary(script, rest) if reason.nil?

        build = Build.new(@prog, @kit, @root)
        flags = Flags.new("", false)
        flags = build.packages_of_last || build.packages(false, quiet: true) if @settings.dependencies?
        with_c = !flags.links.empty?
        interpret(script, rest, flags) unless @settings.aot || with_c

        mode = with_c ? "build" : @settings.on_stale
        mode = ask(reason) if mode == "ask"
        if mode == "build"
          why = with_c ? " (a package has C code, which the interpreter alone does not have)" : ""
          notice "#{reason}: the build runs first#{why}"
          build.run([])
          binary(script, rest)
        end
        notice "#{reason}: the interpreter runs the program (xpin build makes the native part)"
        interpret(script, rest, flags)
      end

      private

      def notice(text)
        $stderr.puts "#{@prog}: #{text}" if @settings.notice?
      end

      # bin/NAME.rb of the project, or nil for a project with `main`
      def program(names)
        main = @settings.main
        if main
          return nil if names.empty?
          raise Failure, "the program starts at #{main} and takes no name: #{@prog} run -- ARG..."
        end
        raise Failure, "run takes one name: #{@prog} run [NAME] [-- ARG...]" if names.size > 1
        all = Dir.glob(File.join(@root, "bin", "*.rb")).map { |f| File.basename(f, ".rb") }.sort
        name = names.first
        if name.nil?
          raise Failure, "bin has no program (bin/NAME.rb)" if all.empty?
          raise Failure, "bin has more than one program (#{all.join(', ')}): #{@prog} run NAME" if all.size > 1
          name = all.first
        elsif !all.include?(name)
          raise Failure, "bin/#{name}.rb is not a file"
        end
        File.join("bin", "#{name}.rb")
      end

      def ask(reason)
        return "interpret" unless $stdin.tty? && $stderr.tty?
        $stderr.print "#{@prog}: #{reason}. Build first? [y/N] "
        $stderr.flush
        answer = $stdin.gets.to_s.strip.downcase
        %w[y yes].include?(answer) ? "build" : "interpret"
      end

      def binary(script, rest)
        start([File.join(@root, Record::BINARY), *(script ? [script] : []), *rest])
      end

      # The interpreter with the directories of the packages. A program
      # with `main` loads the file of `aot` and calls the method, as the
      # binary does.
      def interpret(script, rest, flags)
        cmd = [RbConfig.ruby, *flags.dirs.flat_map { |d| ["-I", d] }]
        if script
          cmd.push(script, *rest)
        else
          aot = File.expand_path(@settings.aot, @root)
          cmd.push("-e", "require #{aot.inspect}; #{@settings.main}(ARGV)", "--", *rest)
        end
        start(cmd)
      end

      # this process becomes the program
      def start(cmd)
        $stdout.flush
        $stderr.flush
        exec(*cmd)
      end
    end
  end
end
