# state.rb -- the build of a project that runs now, and the build that
# failed.
#
#   build/xpin/building   a build runs: its process, the time of its start
#                         and its step. `xpin build` makes the file at its
#                         start and deletes it at its end.
#   build/xpin/failed     the last build failed: the time of its start.
#                         A build that completes deletes the file.
#
# One build of a project runs at a time: the build makes `building` with
# an exclusive open. A file of a process that is not there now (a build
# that a signal stopped) does not count.

require "fileutils"

module Fluxpinel
  module Xpin
    class State
      BUILDING = "build/xpin/building"
      FAILED = "build/xpin/failed"

      def initialize(root)
        @building = File.join(root, BUILDING)
        @failed = File.join(root, FAILED)
      end

      # The build that runs now: { "pid" => ..., "started" => ...,
      # "step" => ... }, or nil.
      def running
        values = read(@building)
        return nil if values.nil?
        pid = values["pid"].to_i
        return nil if pid <= 0
        Process.kill(0, pid)
        values
      rescue Errno::ESRCH
        nil
      rescue Errno::EPERM
        values
      end

      # This process is the build of the project from now on. It answers
      # false when another build runs.
      def claim(started)
        FileUtils.mkdir_p(File.dirname(@building))
        2.times do
          begin
            File.open(@building, File::WRONLY | File::CREAT | File::EXCL) { |f| f.write(text(started, "")) }
            @started = started
            return true
          rescue Errno::EEXIST
            return false if running
            File.delete(@building) if File.exist?(@building)
          end
        end
        false
      end

      def step(what)
        File.write(@building, text(@started, what))
      end

      # the end of the build of this process
      def release(ok)
        if ok
          File.delete(@failed) if File.exist?(@failed)
        else
          File.write(@failed, "started=#{@started}\n")
        end
        File.delete(@building) if File.exist?(@building)
      end

      # the time of the start of the build that failed, or nil
      def failed
        values = read(@failed)
        values && values["started"].to_f
      end

      private

      def text(started, step)
        "pid=#{Process.pid}\nstarted=#{started}\nstep=#{step}\n"
      end

      def read(path)
        return nil unless File.file?(path)
        values = {}
        File.readlines(path, chomp: true).each do |line|
          name, value = line.split("=", 2)
          values[name] = value if value
        end
        values
      end
    end
  end
end
