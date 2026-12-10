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
#   "interpret" runs the program in the interpreter at once, and starts a
#   build in the background (state.rb). "build" builds first. "ask" asks
#   on a terminal, and is "interpret" elsewhere.
# - A build in the background failed, and no file is newer than it: the
#   run starts no build.
# - A package has C code: the interpreter alone does not have that code,
#   so the build runs first, for each value of `on_stale`.
# - The project has no `native_root` and no such package: the interpreter runs the
#   program, and there is nothing to build.
#
# One line on stderr tells what an old binary caused. `notice = "off"`
# of [fluxpinel] stops the line.

require "fileutils"
require "rbconfig"
require "shellwords"

module Fluxpinel
  module Xpin
    class Run
      # the messages of a build that `xpin run` started
      BACKGROUND_LOG = "build/xpin/background.log"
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
        state = State.new(@root)
        running = state.running
        flags = nil
        # a build that runs now owns the files of `spin flags`
        flags = build.packages_of_last || (running ? nil : build.packages(false, quiet: true)) if @settings.dependencies?
        flags ||= Flags.new("", false)
        with_c = !flags.links.empty?
        interpret(script, rest, flags) unless @settings.native_root || with_c

        mode = with_c ? "build" : @settings.on_stale
        mode = ask(reason) if mode == "ask"
        if mode == "build"
          why = with_c ? " (a package has C code, which the interpreter alone does not have)" : ""
          if running
            notice "#{reason}: the run waits for the build that runs now#{why}"
            sleep 0.2 while state.running
            record = Record.read(@root)
            binary(script, rest) if record && record.stale(@kit, @settings, @root).nil?
          else
            notice "#{reason}: the build runs first#{why}"
          end
          build.run([])
          binary(script, rest)
        end
        does = "the interpreter runs #{subject}"
        if running
          notice "#{reason}: #{does}, and a build runs now (#{@prog} status shows it)"
        elsif failed_and_same?(state)
          notice "#{reason}: #{does}. The last build failed (#{@prog} status shows why)"
        else
          background
          notice "#{reason}: #{does}, and a build runs in the background (#{@prog} status shows it)"
        end
        interpret(script, rest, flags)
      end

      private

      # Starts `xpin build` for the project and does not wait. The shell
      # starts it and ends, so the build is not a child of the program.
      def background
        log = File.join(@root, BACKGROUND_LOG)
        FileUtils.mkdir_p(File.dirname(log))
        cmd = [RbConfig.ruby, File.expand_path("../xpin.rb", __dir__), @prog, @kit.path, "build", Build::BACKGROUND]
        pid = spawn("sh", "-c", "#{cmd.shelljoin} > #{log.shellescape} 2>&1 < /dev/null &", chdir: @root)
        Process.wait(pid)
      end

      # The last build failed, and no Ruby file of the project and no
      # file of spin is newer than its start: one more build fails too.
      def failed_and_same?(state)
        at = state.failed
        return false if at.nil?
        out = File.join(@root, "build") + "/"
        files = Dir.glob(File.join(@root, "**", "*.rb")).reject { |f| f.start_with?(out) }
        files += %w[spin.toml spin.lock].map { |f| File.join(@root, f) }.select { |f| File.file?(f) }
        files.none? { |f| File.mtime(f).to_f > at }
      end

      def notice(text)
        $stderr.puts "#{@prog}: #{text}" if @settings.notice?
      end

      # what runs, for the notice (`xpin console` runs IRB, console.rb)
      def subject
        "the program"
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
      # with `main` loads the file of `native_root` and calls the method, as the
      # binary does.
      def interpret(script, rest, flags)
        cmd = [RbConfig.ruby, *flags.dirs.flat_map { |d| ["-I", d] }]
        if script
          cmd.push(script, *rest)
        else
          native = File.expand_path(@settings.native_root, @root)
          cmd.push("-e", "require #{native.inspect}; #{@settings.main}(ARGV)", "--", *rest)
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
