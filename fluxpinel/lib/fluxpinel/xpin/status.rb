# status.rb -- xpin status: the build of the project.
#
# One of these, on stdout:
#
#   - a build runs now: its step, its time, and the time of the last build
#   - the last build failed: the end of its log (status 1)
#   - the binary is up to date
#   - the binary is old, and why
#   - the project has no build

module Fluxpinel
  module Xpin
    class Status
      LOG = "build/xpin/build.log"

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = File.realpath(root)
      end

      def run(args)
        raise Failure, "status takes no argument" unless args.empty?
        settings = Settings.read(File.join(@root, "spin.toml"))
        state = State.new(@root)
        record = Record.read(@root)
        if (now = state.running)
          took = Time.now.to_f - now["started"].to_f
          last = record && record.seconds > 0 ? format(" (the last build took %.1f s)", record.seconds) : ""
          step = now["step"].to_s.empty? ? "it starts" : now["step"]
          puts format("a build runs now: %s, %.1f s%s", step, took, last)
          return 0
        end
        failed = state.failed
        if failed && (record.nil? || failed > record.started)
          puts "the last build failed. The end of #{LOG}:"
          log = File.join(@root, LOG)
          puts File.readlines(log).last(30).join if File.file?(log)
          return 1
        end
        if record.nil?
          puts "the project has no build"
          return 0
        end
        reason = record.stale(@kit, settings, @root)
        at = Time.at(record.started + record.seconds).strftime("%Y-%m-%d %H:%M:%S")
        took = format("%.1f s", record.seconds)
        if reason
          puts "the native part is old: #{reason} (the last build: #{at}, #{took})"
        else
          puts "the native part is up to date (the last build: #{at}, #{took})"
        end
        0
      end
    end
  end
end
